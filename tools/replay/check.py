#!/usr/bin/env python3
"""Replay selected 2.7.7 functions; exit 0 match, 1 difference, 2 setup error."""
import argparse
from itertools import zip_longest
from pathlib import Path
import subprocess
import sys
import tempfile

from oracle import Oracle, SHA256
from source import build

CASES = ("rng", "difficulty", "loot", "sno")


def particle_key(name):
    # Independent fixture construction only. Each backend still has to compute
    # the key from the input spelling and find the right synthetic entry.
    value = 0xcbf29ce484222325
    for byte in ("particle\\" + name.lower()).encode("ascii"):
        value = (value ^ byte) * 0x100000001b3 & 0xffffffffffffffff
    return f"{value:016x}"


def commands(case, seed):
    for selected in CASES if case == "all" else (case,):
        yield f"seed {seed}"
        if selected == "rng":
            for _ in range(64):
                yield "rng"
        elif selected == "difficulty":
            for level in (1, 59, 60, 69, 70):
                for rift in [0] + [v for i in range(30, 76, 5) for v in (i - 1, i)]:
                    for public in (0, 1):
                        for tier in range(20):
                            yield f"difficulty {level} {rift} {tier} {public}"
        elif selected == "loot":
            yield "loot 29 0 100 100"
            yield "loot 70 16 100 100"
            yield "loot 70 2 101 100"
            for _ in range(32):
                for index in range(16):
                    yield f"loot 30 {index} 100 100"
        elif selected == "sno":
            yield f"register 27 101 {particle_key('G_GoldPickup')}"
            yield f"register 27 102 {particle_key('G_Gold_Pickup')}"
            yield "register 1 103 Example"
            for group in (1, 27):
                for name in ("G_GoldPickup", "G_Gold_Pickup", "g_goldpickup", "Missing", "Example", "EXAMPLE"):
                    yield f"sno {group} {name}"
        else:
            raise ValueError(f"unknown case {selected}")


def candidate(exe, lines):
    proc = subprocess.run([str(exe)], input="\n".join(lines) + "\n", text=True,
                          stdout=subprocess.PIPE, timeout=30, check=True)
    return proc.stdout.splitlines()


def records(lines, results):
    requests = [line for line in lines if not line.startswith(("seed ", "register "))]
    return [f"{op} -> {result}" for op, result in zip_longest(requests, results, fillvalue="<EOF>")]


def difference(left, right):
    for n, (a, b) in enumerate(zip_longest(left, right, fillvalue="<EOF>"), 1):
        if a != b:
            return f"first difference at line {n}\n  decomp: {a}\n  switch: {b}"
    return None


def run(args):
    out = args.out.resolve()
    if any((d / ".git").exists() for d in (out, *out.parents)):
        raise ValueError("use a new output directory outside Git")
    if out.exists():
        raise ValueError("output directory already exists; choose a new directory")
    lines = list(commands(args.case, args.seed))
    oracle = None if args.candidate_only else Oracle(args.decomp, args.elf)
    with tempfile.TemporaryDirectory(prefix="replay-") as scratch:
        exe = build(args.decomp.resolve(), Path(scratch))
        left = records(lines, candidate(exe, lines))
    right = records(lines, oracle.run(lines)) if oracle else None
    out.mkdir(mode=0o700, parents=True, exist_ok=False)
    (out / "inputs.txt").write_text("\n".join(lines) + "\n")
    (out / "decomp.txt").write_text("\n".join(left) + "\n")
    print(f"case={args.case} seed={args.seed} decomp={len(left)} records")
    print("Isolated functions: synthetic actor/time, treasure slots (not spawned items), "
          "typed SNO maps (not generated registrations), ASCII strings; no game boot.")
    if right is not None:
        (out / "switch.txt").write_text("\n".join(right) + "\n")
        print(f"Switch 2.7.7 main.elf SHA-256 {SHA256} (Unicorn dynamic translation), {len(right)} records")
        issue = difference(left, right)
        if issue:
            print(issue)
            return 1
    if not left or any("<EOF>" in line for line in left):
        raise ValueError("incomplete candidate output")
    print("MATCH" if oracle else "Candidate only: no console comparison")
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--decomp", type=Path, required=True, help="trusted NSDiablo3Decomp checkout")
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--elf", type=Path, help="own Switch 2.7.7 main.elf")
    mode.add_argument("--candidate-only", action="store_true", help="source smoke run, no comparison")
    p.add_argument("--out", type=Path, required=True, help="new directory outside Git")
    p.add_argument("--case", choices=("all", *CASES), default="all")
    p.add_argument("--seed", type=lambda s: int(s, 0), default=42)
    args = p.parse_args()
    if not 0 <= args.seed <= 0xffffffff:
        p.error("seed must be an unsigned 32-bit integer")
    try:
        return run(args)
    except Exception as exc:
        print(f"replay setup/execution error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
