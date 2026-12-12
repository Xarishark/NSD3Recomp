"""Run selected Switch function bodies with Unicorn's AArch64 dynamic translator."""
import csv
from ctypes import c_int32
from hashlib import sha256
from io import BytesIO
import struct
import platform
import subprocess
import sys

# Public build fingerprint from NSDiablo3Decomp README. All offsets below are
# specific to that ABI; never try them on another build or an unchecked input.
SHA256 = "b462b3f68d0afc80eb2331b2b18c96a86046ef5a459bedc2439aa7959cfa13c5"
BASE = 0x7100000000
RAM = 0x40000000
RNG = RAM + 0x1000
PLAYER = RAM + 0x1100
GLOBALS = RAM + 0x10000
NAME = RAM + 0x20000
END = RAM + 0xff000


def verified(path):
    image = path.read_bytes()
    if sha256(image).hexdigest() != SHA256:
        raise ValueError("not the supported Switch 2.7.7 main.elf (SHA-256 mismatch)")
    return BytesIO(image)


class Oracle:
    def __init__(self, decomp, path):
        image = verified(path)
        # On arm64 macOS Unicorn can SIGILL on its fallback hardware probe if a
        # restricted sandbox denied the normal cache-size query. Fail cleanly.
        if sys.platform == "darwin" and platform.machine() == "arm64":
            probe = subprocess.run(["/usr/sbin/sysctl", "-n", "hw.cachelinesize"],
                                   capture_output=True)
            if probe.returncode:
                raise RuntimeError("Unicorn requires access to hw.cachelinesize on this Mac")
        from elftools.elf.elffile import ELFFile
        from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_PROT_READ, UC_PROT_WRITE
        from unicorn import arm64_const as reg
        self.reg = reg
        self.cpu = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        self.cpu.mem_map(RAM, 0x100000, UC_PROT_READ | UC_PROT_WRITE)
        self.load(ELFFile(image))
        with (decomp / "data/2.7.7/functions.csv").open() as f:
            self.symbols = {r["Name"]: int(r["Address"], 16) for r in csv.DictReader(f)}
        self.loot_fixture()
        self.sno_fixture()

    def load(self, elf):
        for s in elf.iter_segments():
            if s["p_type"] != "PT_LOAD":
                continue
            addr = BASE + s["p_vaddr"]
            size = (s["p_memsz"] + 4095) & ~4095
            flags = s["p_flags"]
            perms = ((flags & 1) << 2) | (flags & 2) | ((flags & 4) >> 2)
            self.cpu.mem_map(addr, size, perms)
            self.cpu.mem_write(addr, s.data())
        for r in elf.get_section_by_name(".rela.dyn").iter_relocations():
            if r["r_info_type"] == 1027:  # R_AARCH64_RELATIVE
                self.pointer(BASE + r["r_offset"], BASE + r["r_addend"])
        dyn = elf.get_section_by_name(".dynsym")
        start = BASE + elf.get_section_by_name(".plt")["sh_addr"] + 32
        self.plt = {dyn.get_symbol(r["r_info_sym"]).name: start + i * 16
                    for i, r in enumerate(elf.get_section_by_name(".rela.plt").iter_relocations())}

    def pointer(self, address, value):
        self.cpu.mem_write(address, struct.pack("<Q", value))

    def hook(self, address, fn, argc):
        from unicorn import UC_HOOK_CODE
        reg = self.reg

        def invoke(cpu, pc, size, data):
            args = [cpu.reg_read(reg.UC_ARM64_REG_X0 + i) for i in range(argc)]
            cpu.reg_write(reg.UC_ARM64_REG_X0, fn(*args) & ((1 << 64) - 1))
            cpu.reg_write(reg.UC_ARM64_REG_PC, cpu.reg_read(reg.UC_ARM64_REG_LR))

        self.cpu.hook_add(UC_HOOK_CODE, invoke, begin=address, end=address)

    def loot_fixture(self):
        # One valid actor with id 0. Preserve the inlined ACD lookup, including
        # its page walk; only the TLS root and attribute accessors are external.
        slot, local, game, pool, store, pages, actor = (RAM + i * 4096 for i in range(2, 9))
        for address, target in [(slot, local), (local, game), (game + 0x198, pool),
                                (pool, store), (store + 0x120, pages), (pages, actor)]:
            self.pointer(address, target)
        self.cpu.mem_write(store + 0x100, struct.pack("<I", 1))
        self.hook(self.symbols["_ZN8Blizzard6Thread15GetLocalStorageEPKNS0_7TLSSlotE"], lambda: slot, 0)

        def attribute(ptr, key):
            if ptr != actor:
                raise ValueError("unexpected actor in loot fixture")
            return self.attributes[c_int32(key).value]

        self.hook(self.symbols["_ZNK15ActorCommonData16AttributesGetIntE13FastAttribKey"], attribute, 2)
        self.hook(self.symbols["_Z17GameGetServerTimev"], lambda: self.now, 0)
        self.hook(self.symbols["_Z11SGameGetRNGv"], lambda: RNG, 0)
        self.hook(self.symbols["_Z12GlobalSNOGeti"], lambda slot: slot, 1)

    def sno_fixture(self):
        self.pointer(BASE + 0x1a216f0, GLOBALS)
        self.cpu.mem_write(NAME + 256, b"Particle\0")
        self.hook(self.symbols["_Z15SNOGroupGetNamei"], lambda: NAME + 256, 0)
        self.nodes = RAM + 0x30000
        # Offset to mask, then bucket-vector pointer. Zero-filled RAM gives
        # mask=0, selecting the same bucket even when no keys are registered.
        for group, offset in ((27, 0x11f0), (1, 0x5890)):
            table = GLOBALS + group * 128 + offset
            self.pointer(table + 16, RAM + 0x21000 + group * 8)

        def string(ptr):
            return bytes(self.cpu.mem_read(ptr, 256)).split(b"\0", 1)[0]

        def copy(dst, src, count):
            if count > 4096:
                raise ValueError("unexpected string size")
            self.cpu.mem_write(dst, string(src)[:count].ljust(count, b"\0"))
            return dst

        # Only equality and the ASCII subset are observable in this fixture.
        self.hook(self.plt["strlen"], lambda p: len(string(p)), 1)
        self.hook(self.plt["strncpy"], copy, 3)
        self.hook(self.plt["strcmp"], lambda a, b: int(string(a) != string(b)), 2)
        self.hook(self.plt["strcasecmp"], lambda a, b: int(string(a).lower() != string(b).lower()), 2)
        self.hook(self.plt["tolower"], lambda c: bytes([c]).lower()[0], 1)

    def register(self, group, value, key):
        # A one-bucket map forces the original lookup to check collisions.
        bucket = RAM + 0x21000 + group * 8
        node = self.nodes
        self.nodes += 512
        self.cpu.mem_write(node, bytes(self.cpu.mem_read(bucket, 8)))
        self.pointer(node + 8, node + 32)
        self.cpu.mem_write(node + 16, struct.pack("<i", value))
        self.cpu.mem_write(node + 32, bytes.fromhex(key) if group == 27 else key.encode("ascii") + b"\0")
        self.pointer(bucket, node)

    def call(self, symbol, *args):
        cpu, reg = self.cpu, self.reg
        for i, arg in enumerate(args):
            cpu.reg_write(reg.UC_ARM64_REG_X0 + i, arg)
        cpu.reg_write(reg.UC_ARM64_REG_SP, RAM + 0xf0000)
        cpu.reg_write(reg.UC_ARM64_REG_LR, END)
        try:
            cpu.emu_start(self.symbols[symbol], END, count=25000)
        except Exception as exc:
            raise RuntimeError(f"{symbol} at {cpu.reg_read(reg.UC_ARM64_REG_PC):#x}: {exc}") from exc
        if cpu.reg_read(reg.UC_ARM64_REG_PC) != END:
            raise RuntimeError(f"{symbol} did not return within instruction budget")
        return cpu.reg_read(reg.UC_ARM64_REG_X0) & 0xffffffff

    def run(self, lines):
        for line in lines:
            op, *args = line.split()
            if op == "seed":
                self.call("_Z20RandSetSeed_InternalR3RNGj", RNG, int(args[0]))
                continue
            if op == "register":
                self.register(int(args[0]), int(args[1]), args[2])
                continue
            if op == "rng":
                result = self.call("_Z12RandGetDWordR3RNG", RNG)
            elif op == "difficulty":
                result = self.call("_Z21PlayerCanPlayHandicapiiib", *map(int, args))
            elif op == "loot":
                level, index, next_time, self.now = map(int, args)
                self.attributes = {-0xfc7: level, -0xfc7 + 0x51f: index, -0xfc7 + 0x520: next_time}
                result = c_int32(self.call("_Z31LootGetCatchupLootTreasureClassP6Player", PLAYER)).value
            elif op == "sno":
                self.cpu.mem_write(NAME, args[1].encode("ascii") + b"\0")
                result = c_int32(self.call("_Z17SNOFileLookupGUIDiPKc", int(args[0]), NAME)).value
            else:
                raise ValueError(f"unknown replay command {op}")
            seed, carry = struct.unpack("<II", self.cpu.mem_read(RNG, 8))
            yield f"{result} {seed} {carry}"
