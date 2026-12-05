#!/usr/bin/env python3
"""ps4pack.py: an optional PS4 pack for the Loose Files mod, built from your own copy of the
PS4 release (Reaper of Souls - Ultimate Evil Edition, CUSA00242).

Four parts, each on its own or together, and more for the PS4-only route (below):

  --textures  the PS4's larger copies of 17,517 textures (most are twice the Switch's
              width and height), converted to the Switch's layout. About 3.4 GB.
  --video     the cutscenes' 1080p picture where the Switch's is smaller (720p or
              1280x544): 82 films, about 5.6 GB for one language.
  --sound     the cutscenes' 5.1 sound where the Switch's is stereo: 24 films. The other
              films' sound is encoded the same on both.
  --fonts     the PS4's glyph sets for 1080 and 2160 lines (the Switch's stop at 900),
              added to the game's fonts for English, Spanish and French. About 150 MB.

The PS4-only route, steps toward running from the PS4's data alone. On their own they change
nothing you would see, as the files they write equal the Switch's in what the game reads:

  --data      the 132,780 data files (actors, monsters, powers, scenes, worlds, sounds and
              the rest) whose definition is the same on both and only the 16-byte header
              differs, written as they are. The Loose Files mod reads a PS4 header as the
              Switch's (src/mods/loose_files.cpp). About 1.1 GB.
  --strings   the string lists the game asks a label of that the PS4's lack, for English,
              Spanish and French: the first-run autosave notice, which the PS4 keeps under
              its own label (AutosaveWarningScreenText_PS4), is added under the game's
              (_Switch; STRING_ALIASES). The other lists are read from the archives.
  --ui        the 424 UI layouts with the Switch's header: 378 are the Switch's but for it,
              22 are laid out differently and 24 (the auction house) only the PS4 has.
  --materials the 3,823 materials (one is the PS4's alone). The PS4's also name normal maps (mostly the terrain's
              made-up *_autonm maps) that the Switch does not ship; a texture the game does
              not have is taken out of its material, as the Switch's copies do, and the
              header is the Switch's. 3,811 then equal the Switch's; 11 keep a flat normal
              map (flat_nm) the Switch's leave out.
  --particles the 21,691 particle systems. The Switch's Particle (version 213) adds one
              field, ParticleQuad, a trimmed quad for each frame of the texture, so less
              of each billboard is drawn where the texture is clear; the PS4's (192) has
              none. It is added empty, and the game then draws each frame's whole quad
              (tDefaultParticleQuadPos), which looks the same. Everything else then
              equals the Switch's, in all 21,691. It needs the 2.7.7 type tables:
              --types, made by a build with D3_MOD_LOOSE_FILES as tools/port10 does
              (D3_DUMP_TYPES=build/port10/types277.json).
  --models    the 11,455 models (appearances). The PS4's vertices carry a tangent and a
              bitangent (8 bytes) that the Switch's do not, and store vertex colours
              B,G,R,A where the Switch's are R,G,B,A. The pack drops the 8 bytes, swaps
              the colours and lays the file out again (needs --types too). Checked
              against the Switch's copy with the bone palette and triangle order set
              aside: 10,747 then have the same data and draw the same triangles; 671
              differ only in values each platform's tools baked on their own (light
              samples, bounds in the last bits); 37 have a different skinned mesh. The
              Switch's tools also merged some vertices that became the same without
              their tangents; the pack keeps them all, which costs a little memory.
  --soundbanks the 31,662 sound effect banks. The PS4's are ATRAC9; each is decoded with
              your ffmpeg to 16-bit PCM (FMOD's codec 2, which the game's sound host
              plays), so they grow about nine times, to about 6 GB: the Switch's are FMOD
              ADPCM at 22 or 44 kHz, the PS4's mostly 48 kHz. ATRAC9 starts 256 samples
              late (its encoder delay); the PS4's frame counts and loop points leave it
              out, as the decoded sound is lined up with the Switch's once it is skipped,
              so the pack skips it too. Each bank's .sbk is written with the new file
              sizes, which the game hands FMOD as each file's length.
  --shaders PROGRAMS
              the shader files with the PS4's own programs in them: each program is
              wrapped as the GLSLC output the game reads, its reflection made from the
              PS4's, so the game sets the PS4's constant offsets (tools/ps4shader/direct.py).
              Each program goes to PROGRAMS with its plan; translate them with
              build/ps4shader/ps4shader METAL PROGRAMS/*.gnm and run with
              D3_PS4_SHADERS=METAL. A file the game draws another way than the PS4 build
              (FXAA, gamma correction) or with a program that cannot be converted stays the
              Switch's.
  --authored  with --shaders, for a game folder with no Switch files (tools/ps4/ps4game.py):
              FXAA and gamma correction get hand-written pixel shaders
              (tools/ps4shader/authored), written to PROGRAMS as <hash>.metal, and for the
              Vulkan renderer as <hash>.frag with <hash>.vk (compiled to <hash>.spv when
              glslangValidator is found); copy them to METAL with the translations. A stage that cannot be converted gets an
              empty program, so what it draws is left out.
  --no-switch reads nothing of the Switch's: no --game. Each file keeps the PS4's header,
              which the Loose Files mod gives the game's version as it reads the folder's
              copy; --data is not needed, as the mod does the same for the archives' files.
              Fonts hold only the PS4's 1080- and 2160-line sets, the 1080-line ones also
              used for smaller windows. Implies --authored; --textures, --data, --video and
              --sound compare with the Switch's files and are refused. For the PS4-only route:

                  python3 tools/ps4/ps4pack.py --no-switch --ps4 /path/to/PS4 --all-textures \
                      --fonts --strings --ui --materials --particles --models --soundbanks --shaders PROGRAMS

The counts are for the base game with update 1.47 (game 2.7.7, the Switch's version): --ps4
takes the folder holding both, reads the base game's archives, then the update's
replacements and its patches in version order.

Only films a chosen part makes better are written. A film is the PS4's as it is when
nothing else about it differs; otherwise the parts not chosen stay the Switch's and the
film is remuxed with ffmpeg (needed only then: the 5.1 films with --video or --sound
alone, and Acts II to IV's first interstitials, where the Switch's add two sound tracks
at the end that no hero hears). Without the update, the PS4 has no films for the
Necromancer or the Diablo 1 event; those stay the Switch's. Sound effects and music are not in the pack: the PS4's
sound effects are ATRAC9 at about half the Switch's bit rate, and its music files are the
Switch's.

Everything written is listed in ps4pack.txt in the output folder. A later run rewrites the
parts it is given, deleting those parts' files it did not write this time, and keeps the
other parts' files; --remove deletes all of them. A part written with --no-switch is marked
there (#no-switch-part), and when every file listed is from such a part the file holds the
line "#pack<TAB>no-switch", which a build with no Switch files checks for. A file already in the folder that the pack did not write (a ported 1.0 arena's,
say) is left alone and reported.

    python3 tools/ps4/ps4pack.py --ps4 /path/to/PS4 --textures --video --sound

--archive writes the files into one archive in the output folder, data.d3pack, instead of
one file each (tools/make_pack_archive.py has the format): the game then opens one file
instead of tens of thousands as it starts, which on Windows saves about 90 s at a first start
(each new file is checked by the virus scanner), and nothing is written twice. The text files
at the top (index.txt, ps4pack.txt) stay files. A later run adds to the archive, replacing
the files it writes again; the copies it replaces become dead space, and the archive is
rewritten without them once they pass a tenth of it. A file of an earlier run without
--archive moves into the archive when its part is written again.

How the PS4's textures are stored: each one has the same definition as the Switch's (version
66, the same formats and frames), but its image is the bare mip chain, largest first, with
no NVN package. Each level is in 8x8-block tiles, the blocks inside a tile in Morton (Z)
order and the tiles in row order, and each level is padded to a whole number of tiles. The
Switch's copy usually drops the top level (dwMipMapLevelMin 1); the pack keeps the Switch's
definition, sets the PS4's size and levels and writes them as an NVN package
(tools/port10/texture.py). Before a texture is used, its 64-pixel level is compared with the
Switch's: the ones whose picture differs (baked lighting masks, mostly) are left out.
"""
import argparse
import bisect
import functools
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

import numpy as np

NO_SWITCH = False   # --no-switch: nothing of the Switch's is read

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'tools', 'port10'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import texture as T  # noqa: E402
from cpk import CPK, has_cpk_header, read_toc  # noqa: E402
import make_pack_archive as packfile  # noqa: E402

ARCHIVES = ['Act1', 'Act2', 'Act3', 'Act4', 'Act5', 'ClientCommon', 'Common', 'CoreCommon', 'ServerCommon']
B = 0x10                      # the file header before the definition
# Texture formats the pack converts: (pixels per block side, bytes per block, NVN format).
# 9 and 10 DXT1, 11 DXT3, 12 DXT5, 43 a two-channel normal map in 16-byte blocks; 0 is
# uncompressed 8-bit RGBA (the PS4 stores it B,G,R,A). The NVN formats are the ones the
# Switch's own files use for each.
FORMATS = {9: (4, 8, 0x42), 10: (4, 8, 0x42), 11: (4, 16, 0x43), 12: (4, 16, 0x44), 43: (4, 16, 0x44),
           0: (1, 4, 0x25), 23: (1, 1, 0x01),   # 23: a font atlas, one 8-bit channel
           4: (1, 2, 0x3b), 7: (1, 1, 0x01)}    # 4: 16-bit 5-5-5-1 (UI); 7: one 8-bit channel (UI)
LEVEL_ALIGN = 0x100           # each PS4 level starts on a 256-byte boundary
MANIFEST = 'ps4pack.txt'
# ps4pack.txt's marks: one NO_SWITCH_PART line per part written with --no-switch, and
# NO_SWITCH_PACK when every file listed is from such a part (what a build with no Switch
# files checks for before it uses the folder).
NO_SWITCH_PART = '#no-switch-part'
NO_SWITCH_PACK = '#pack\tno-switch'
MAX_DIFF = 8.0                # mean colour difference (0-255) above which a picture "differs"


def counter(name, total):
    """Progress lines `[n/N] name` (tools/release.py moves its bar on them): one at the start
    and about one a percent after it. Returns tick(n), n the number of files looked at."""
    step = max(1, total // 100)
    last = [0]
    print('[0/%d] %s' % (total, name), flush=True)

    def tick(n):
        if n - last[0] >= step or (n == total and last[0] != n):
            last[0] = n
            print('[%d/%d] %s' % (n, total, name), flush=True)
    return tick


# --- archives ---------------------------------------------------------------------------

class Archives:
    """Opened CPKs, and which archive holds each name (the Switch's patches over its base)."""

    def __init__(self):
        self.open = {}

    def cpk(self, path):
        if path not in self.open:
            c = CPK(path)
            c.index = {n.lower(): i for i, n in enumerate(c.names)}
            self.open[path] = c
        return self.open[path]

    def read(self, path, name):
        return self.cpk(path).find(name)

    def head(self, path, name, size=0x80):
        c = self.cpk(path)
        _, sz, _, li = c.info(c.index[name.lower()])
        return c.read_at(c.loc.get(li * c.lb, c.lb), min(sz, size))

    def size(self, path, name):
        c = self.cpk(path)
        return c.info(c.index[name.lower()])[1]


def game_folders(paths, *, find_neighbor=True):
    """The game folders under each path, base game first: a path holding CPKs/ is one; a path
    without one gives each folder inside it that holds CPKs/ (a base game and its update side
    by side), with the base first. An already-current merged game needs no other folders from that
    parent. With no update among them, find it beside the game unless the caller will supply it."""
    out = []
    for p in paths:
        if os.path.isdir(os.path.join(p, 'CPKs')):
            out.append(p)
            continue
        subs = sorted(os.path.join(p, d) for d in os.listdir(p) if os.path.isdir(os.path.join(p, d, 'CPKs')))
        ordered = sorted(subs, key=lambda d: (not is_base_game(d, read_sfo(d)), has_update(d)))
        if ordered and has_last_patch(ordered[:1]):
            ordered = ordered[:1]
        out.extend(ordered)
    if find_neighbor and out and not any(has_update(d) for d in out):
        out += [d for d in (patch_beside(d) for d in out) if d and d not in out][:1]
    return out


# Names an update's dump is given beside its game (CUSA00242-patch, as shadPS4 names it, or
# CUSA00242-UPDATE), compared without case.
PATCH_SUFFIXES = ('-patch', '-update', '_patch', '_update')


def has_update(folder):
    return os.path.isdir(os.path.join(folder, 'Update', 'CPKs'))


def is_base_game(folder, sfo):
    """Identify a base dump when the metadata is missing or belongs to the patch."""
    category = str((sfo or {}).get('CATEGORY', ''))
    if category == 'gd':
        return True
    if category.startswith('gp') and not has_update(folder):
        return False
    names = ('Common', 'CoreCommon', 'Act1', 'Act2', 'Act3', 'Act4', 'Act5')
    return all(has_cpk_header(os.path.join(folder, 'CPKs', name + '.cpk')) for name in names)


# The PS4 releases the game is built from: the American (CUSA00242) and European (CUSA00433)
# Reaper of Souls - Ultimate Evil Edition. Both are updated to game version 2.7.7.
TITLES = {'CUSA00242': 'American', 'CUSA00433': 'European'}

# The update's last patch archive: an update folder holding it is at game version 2.7.7,
# whatever its APP_VER (update 1.47 for CUSA00242).
LAST_PATCH = 'Patch2_7_7.cpk'


def has_last_patch(folders):
    """Whether any of the folders' Update/CPKs holds the 2.7.7 patch (compared without case)."""
    for f in folders:
        try:
            with os.scandir(os.path.join(f, 'Update', 'CPKs')) as archives:
                if any(a.name.lower() == LAST_PATCH.lower() and has_cpk_header(a.path) for a in archives):
                    return True
        except OSError:
            pass
    return False


def languages(folders):
    """The languages of the folders' archives (enUS_Common.cpk -> enUS), sorted."""
    found = set()
    for f in folders:
        for sub in ('CPKs', os.path.join('Update', 'CPKs')):
            try:
                names = os.listdir(os.path.join(f, sub))
            except OSError:
                continue
            for n in names:
                m = re.match(r'([a-z]{2}[A-Z]{2})_.*\.cpk$', n, re.I)
                if m:
                    found.add(m.group(1)[:2].lower() + m.group(1)[2:].upper())
    return sorted(found)


def patch_beside(game):
    """The update's folder beside a game folder (<game>-patch and the like) holding CPKs/ and
    Update/CPKs/, or None."""
    parent, name = os.path.split(os.path.normpath(game))
    try:
        names = sorted(os.listdir(parent or '.'))
    except OSError:
        return None
    wanted = [name.lower() + s for s in PATCH_SUFFIXES]
    for want in wanted:
        for d in names:
            path = os.path.join(parent, d)
            if d.lower() == want and os.path.isdir(os.path.join(path, 'CPKs')) and has_update(path):
                return path
    return None


def read_sfo(folder):
    """sce_sys/param.sfo's values ({'TITLE_ID': 'CUSA00242', 'CATEGORY': 'gd', 'APP_VER':
    '01.00', ...}), or None when the folder has none or it can't be read. CATEGORY is gd for a
    game and gp for its update. A merged dump can carry either param.sfo. Its archives are
    what tell whether it contains the game and its update."""
    try:
        with open(os.path.join(folder, 'sce_sys', 'param.sfo'), 'rb') as f:
            data = f.read(1 << 16)
        magic, _, keys, values, count = struct.unpack_from('<4sIIII', data)
        if magic != b'\0PSF':
            return None
        out = {}
        for i in range(count):
            key_off, fmt, size, _, value_off = struct.unpack_from('<HHIII', data, 20 + 16 * i)
            key = data[keys + key_off:data.index(b'\0', keys + key_off)].decode('ascii')
            raw = data[values + value_off:values + value_off + size]
            if fmt == 0x0404:
                out[key] = struct.unpack('<I', raw[:4])[0]
            else:
                out[key] = raw.split(b'\0', 1)[0].decode('utf-8', 'replace')
        return out
    except (OSError, struct.error, ValueError, UnicodeDecodeError):
        return None


def patch_order(f):
    """Patch2_6_10b.cpk -> ((2, 6, 10, 'b'), 0); a language's patch (enUS_Patch...) after."""
    lang, _, rest = f[:-4].rpartition('Patch')
    key = []
    for x in rest.split('_'):
        digits = x.rstrip('abcdefghijklmnopqrstuvwxyz')
        key.append((int(digits) if digits else 0, x[len(digits):]))
    return key, 1 if lang else 0


def game_files(arc, folders, prefix, archive, locale=None):
    """{lower name: (archive path, name)} for names under prefix: each base archive that
    archive(file name) accepts, a later folder's copy of an archive replacing an earlier's
    (an update's CPKs/), then the patches in Update/CPKs (and the language's, with locale)
    in version order, a later one's copy of a name winning."""
    def add(out, path):
        for n in arc.cpk(path).names:
            if n.lower().startswith(prefix):
                out[n.lower()] = (path, n)

    out, bases, patches = {}, {}, {}
    for d in folders:
        for f in os.listdir(os.path.join(d, 'CPKs')):
            if f.endswith('.cpk') and archive(f[:-4]):
                bases[f] = os.path.join(d, 'CPKs', f)
        upd = os.path.join(d, 'Update', 'CPKs')
        if os.path.isdir(upd):
            for f in os.listdir(upd):
                if f.endswith('.cpk') and (f.startswith('Patch') or (locale and f.lower().startswith(locale.lower() + '_patch'))):
                    patches[f] = os.path.join(upd, f)
    for f in sorted(bases):
        add(out, bases[f])
    for f in sorted(patches, key=patch_order):
        add(out, patches[f])
    return out


def cutscene_archive(locale):
    return lambda a: a.lower().startswith(locale.lower() + '_') and 'cutscene' in a.lower()


# --- textures ---------------------------------------------------------------------------

def _morton(i):
    x = y = 0
    for b in range(3):
        x |= ((i >> (2 * b)) & 1) << b
        y |= ((i >> (2 * b + 1)) & 1) << b
    return x, y


MORTON = [_morton(i) for i in range(64)]


def untile(data, bw, bh, bb):
    """One PS4 level (8x8-element tiles, Morton inside; an element is a block or, uncompressed,
    a pixel) -> elements in row order."""
    tw, th = (bw + 7) // 8, (bh + 7) // 8
    src = np.frombuffer(data, np.uint8)[:tw * th * 64 * bb].reshape(th, tw, 64, bb)
    out = np.empty((th * 8, tw * 8, bb), np.uint8)
    for i, (x, y) in enumerate(MORTON):
        out[y::8, x::8] = src[:, :, i]
    return out[:bh, :bw].tobytes()


def untile_thick(data, w, h, d, bb):
    """A PS4 volume level (8x8x4-element tiles, the element bits x0 y0 x1 z0 y1 z1 x2 y2 inside
    one; tiles across, then down, then each 4 slices) -> elements in slice, row order.
    Established from the colour lookup tables, which match the Switch's exactly."""
    tw, th, td = (w + 7) // 8, (h + 7) // 8, (d + 3) // 4
    src = np.frombuffer(data, np.uint8)[:tw * th * td * 256 * bb].reshape(td, th, tw, 256, bb)
    out = np.empty((td * 4, th * 8, tw * 8, bb), np.uint8)
    for i in range(256):
        x = (i & 1) | (i >> 1 & 2) | (i >> 4 & 4)
        y = (i >> 1 & 1) | (i >> 3 & 2) | (i >> 5 & 4)
        z = (i >> 3 & 1) | (i >> 4 & 2)
        out[z::4, y::8, x::8] = src[:, :, :, i]
    return out[:d, :h, :w].tobytes()


def swizzle3d(plain, row_bytes, rows, slices):
    """A plain volume -> the Switch's 3D block-linear layout: blocks one tile (8 rows) high and
    up to 16 slices deep (Deswizzle3D in src/gfx/metal/nvn_metal.mm)."""
    bd = 16
    while bd > 1 and slices <= bd // 2:
        bd //= 2
    ta = T._align(row_bytes, 64) // 64
    down = (rows + 7) // 8
    block = 512 * bd
    out = bytearray(ta * down * block * ((slices + bd - 1) // bd))
    for z in range(slices):
        zb = (z // bd) * ta * down * block + (z % bd) * 512
        for y in range(rows):
            rb = zb + (y // 8) * ta * block
            line = (z * rows + y) * row_bytes
            for x in range(0, row_bytes, 16):
                o = rb + (x // 64) * block + ((x % 64) // 32) * 256 + ((y % 8) // 2) * 64 + ((x % 32) // 16) * 32 + (y % 2) * 16
                out[o:o + 16] = plain[line + x:line + x + 16]
    return bytes(out)


@functools.lru_cache(None)
def _swizzle_map(row_bytes, rows):
    """For each 16 bytes of a Switch block-linear level, which 16 of the plain rows (or -1)."""
    bh = T._block_height(rows)
    ta = T._align(row_bytes, 64) // 64
    bk = 512 * bh
    size = T._align(row_bytes, 64) * T._align(rows, 8 * bh)
    idx = np.full(size // 16, -1, np.int64)
    ys, xs = np.meshgrid(np.arange(rows), np.arange(0, row_bytes, 16), indexing='ij')
    tr = ys // 8
    at = ((tr // bh) * ta * bk + (tr % bh) * 512 + (xs // 64) * bk + ((xs % 64) // 32) * 256
          + ((ys % 8) // 2) * 64 + ((xs % 32) // 16) * 32 + (ys % 2) * 16)
    idx[at.ravel() // 16] = (ys * row_bytes + xs).ravel() // 16
    return idx, size


def swizzle(plain, row_bytes, rows, _slow=T.swizzle):
    """texture.swizzle, with numpy (the same bytes; rows of 8 bytes go the slow way)."""
    if row_bytes % 16:
        return _slow(plain, row_bytes, rows)
    idx, size = _swizzle_map(row_bytes, rows)
    src = np.frombuffer(plain, np.uint8).reshape(-1, 16)
    out = np.zeros((size // 16, 16), np.uint8)
    used = idx >= 0
    out[used] = src[idx[used]]
    return out.tobytes()


def deswizzle(data, row_bytes, rows):
    idx, size = _swizzle_map(row_bytes, rows) if row_bytes % 16 == 0 else (None, 0)
    if idx is None:  # 8-byte rows: a 4-pixel-wide DXT1 level, too small to compare
        return None
    src = np.frombuffer(data, np.uint8)[:size].reshape(-1, 16)
    out = np.zeros((row_bytes * rows // 16, 16), np.uint8)
    used = idx >= 0
    out[idx[used]] = src[used]
    return out.tobytes()


def colours(blocks, bw, bh, bb):
    """The colour part of DXT blocks -> (bh*4, bw*4, 3) float pixels."""
    a = np.frombuffer(blocks, np.uint8)[:bw * bh * bb].reshape(bh, bw, bb).astype(np.uint32)
    o = bb - 8
    c0 = a[..., o] | (a[..., o + 1] << 8)
    c1 = a[..., o + 2] | (a[..., o + 3] << 8)
    sel = a[..., o + 4] | (a[..., o + 5] << 8) | (a[..., o + 6] << 16) | (a[..., o + 7] << 24)

    def rgb(c):
        return np.stack([((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31], -1)
    p0, p1 = rgb(c0), rgb(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 2)
    out = np.empty((bh, 4, bw, 4, 3))
    for y in range(4):
        for x in range(4):
            s = (sel >> (2 * (y * 4 + x))) & 3
            out[:, y, :, x] = np.take_along_axis(pal, s[..., None, None].repeat(3, -1), 2)[:, :, 0]
    return out.reshape(bh * 4, bw * 4, 3)


def pixels(fmt, plain, ew, eh):
    """A level's colour as (rows, columns, 3) floats, for comparing two copies."""
    dim, bb, _ = FORMATS[fmt]
    if dim == 4:
        return colours(plain, ew, eh, bb)
    return np.frombuffer(plain, np.uint8)[:ew * eh * bb].reshape(eh, ew, bb)[..., :3].astype(float)


def ps4_levels(d):
    """The PS4 texture's levels as [(width, height, plain elements)], or None."""
    fmt, w, h, _, _, _, lo, hi = struct.unpack_from('<8I', d, B + 0x10)
    off, size = struct.unpack_from('<2I', d, B + 0x30)
    payload = d[B + off:B + off + size]
    dim, bb, _ = FORMATS[fmt]
    at, levels = 0, []
    for i in range(hi - lo + 1):
        lw, lh = max(w >> i, 1), max(h >> i, 1)
        ew, eh = (lw + dim - 1) // dim, (lh + dim - 1) // dim
        n = ((ew + 7) // 8) * ((eh + 7) // 8) * 64 * bb
        n = (n + LEVEL_ALIGN - 1) // LEVEL_ALIGN * LEVEL_ALIGN
        if at + n > len(payload):
            return None
        plain = untile(payload[at:at + n], ew, eh, bb)
        if fmt == 0:  # B,G,R,A -> the Switch's R,G,B,A
            a = np.frombuffer(plain, np.uint8).reshape(-1, 4)
            plain = a[:, [2, 1, 0, 3]].tobytes()
        elif fmt == 4:  # the 5-bit red and blue the other way round from the Switch's
            a = np.frombuffer(plain, np.uint16)
            plain = ((a & 0x83e0) | ((a & 0x1f) << 10) | ((a >> 10) & 0x1f)).astype(np.uint16).tobytes()
        levels.append((lw, lh, plain))
        at += n
    return levels if at == len(payload) else None


def ps4_cube(d):
    """The PS4 cube map's faces, each [(width, height, plain elements)] by level, or None.
    Each level holds the faces' copies of it (each as ps4_levels has a level) in eight slots,
    six used, or with one level in six; the faces match the Switch's in order."""
    fmt, w, h, faces, _, _, lo, hi = struct.unpack_from('<8I', d, B + 0x10)
    off, size = struct.unpack_from('<2I', d, B + 0x30)
    payload = d[B + off:B + off + size]
    dim, bb, _ = FORMATS[fmt]
    sizes = []
    for i in range(hi - lo + 1):
        lw, lh = max(w >> i, 1), max(h >> i, 1)
        ew, eh = (lw + dim - 1) // dim, (lh + dim - 1) // dim
        n = ((ew + 7) // 8) * ((eh + 7) // 8) * 64 * bb
        sizes.append((lw, lh, ew, eh, (n + LEVEL_ALIGN - 1) // LEVEL_ALIGN * LEVEL_ALIGN))
    slots = next((k for k in (8, 6) if k * sum(x[4] for x in sizes) == len(payload)), None)
    if slots is None:
        return None
    at, out = 0, [[] for _ in range(6)]
    for lw, lh, ew, eh, n in sizes:
        for f in range(6):
            plain = untile(payload[at + f * n:at + (f + 1) * n], ew, eh, bb)
            if fmt == 0:
                plain = np.frombuffer(plain, np.uint8).reshape(-1, 4)[:, [2, 1, 0, 3]].tobytes()
            out[f].append((lw, lh, plain))
        at += slots * n
    return out


def switch_level(d, width):
    """The Switch texture's level of that width as (width, height, plain elements), or None."""
    off, size = struct.unpack_from('<2I', d, B + 0x30)
    pkg = d[B + off:B + off + size]
    if pkg[:4] != b'DFvN':
        return None
    hdr = pkg[0x34:]
    _, _, w, h, _, _, _, n, _ = struct.unpack_from('<QIIIIIIII', hdr)
    offsets = struct.unpack_from('<17I', hdr, 0x28)[:n]
    data_at = struct.unpack_from('<Q', pkg, 0x34 + 0x78 + 0x10)[0] + 0x34 + 0x78
    dim, bb, _ = FORMATS[struct.unpack_from('<I', d, B + 0x10)[0]]
    for i in range(n):
        lw, lh = max(w >> i, 1), max(h >> i, 1)
        if lw == width:
            plain = deswizzle(pkg[data_at + offsets[i]:], (lw + dim - 1) // dim * bb, (lh + dim - 1) // dim)
            return None if plain is None else (lw, lh, plain)
    return None


def package(fmt, width, height, levels, depth=1, faces=None):
    """Plain levels, largest first -> an NVN texture package (tools/port10/texture.py's,
    for any of FORMATS, with the layout word the Switch's own files have: log2 of the first
    level's block height). A volume (`depth` above 1) has one level. A cube map gives
    `faces`, six lists of levels in place of `levels`: each face's levels follow the last's."""
    dim, bb, nvn = FORMATS[fmt]
    data, offsets = bytearray(), []
    for f, face in enumerate(faces or [levels]):
        for i, plain in enumerate(face):
            w, h = max(width >> i, 1), max(height >> i, 1)
            if f == 0:
                offsets.append(len(data))
            if depth > 1:
                data += swizzle3d(plain, w * bb, h, depth)
            else:
                data += swizzle(plain, (w + dim - 1) // dim * bb, (h + dim - 1) // dim)
        if f == 0:
            stride = len(data)
    levels = faces[0] if faces else levels
    if depth > 1:               # log2 of the block depth (blocks are one tile high), as swizzle3d
        bd = 16
        while bd > 1 and depth <= bd // 2:
            bd //= 2
        layout = (bd.bit_length() - 1) << 4
    else:
        layout = T._block_height((height + dim - 1) // dim).bit_length() - 1
    header = struct.pack('<QIIIIIIII17I', len(data), T.DATA_ALIGN, width, height, depth,
                         8 if faces else 2 if depth > 1 else 1, nvn, len(levels), stride,
                         *(offsets + [0] * (17 - len(offsets))))
    header += struct.pack('<Iii', layout, 0x10007, 0)
    out = bytearray(struct.pack('<4sIII', b'DFvN', 0x10, 1, 1))
    out += T._block_header(0x78, 0x24, 2, 0) + header
    at = len(out)
    start = T._align(at + 0x24, T.DATA_ALIGN)
    out += T._block_header(len(data), start - at, 3, 1)
    out += b'\0' * (start - len(out)) + data
    out += T._block_header(0x18, 0x24, 5, 2) + struct.pack('<6I', 0, 0, 1, 1, 0, 0)
    return bytes(out)


def convert_texture(p, n):
    """PS4 and Switch texture files -> (the Switch's at the PS4's size, note) or (None, why)."""
    fmt, w, h, faces = struct.unpack_from('<4I', p, B + 0x10)
    if fmt not in FORMATS:
        return None, 'format %d not converted' % fmt
    if faces != 1:
        # Only the first face of a PS4 cube map is a plain image; the rest are laid out
        # some other way. They are small lighting (irradiance) maps, so little is lost.
        return None, 'cube map not converted'
    if struct.unpack_from('<I', n, B + 0x10)[0] != fmt:
        return None, 'the Switch has another format'
    if struct.unpack_from('<I', p, B + 0x210)[0] != struct.unpack_from('<I', n, B + 0x210)[0]:
        return None, 'a different number of frames'
    levels = ps4_levels(p)
    if levels is None:
        return None, 'image size not as expected'
    dim = FORMATS[fmt][0]
    if dim == 4:
        levels = [lv for lv in levels if lv[0] >= 4 and lv[1] >= 4]  # 2.7.7 stops at 4x4
    nw, nh = struct.unpack_from('<2I', n, B + 0x14)
    cw = min(nw, 64)
    ref = switch_level(n, cw)
    mine = next((lv for lv in levels if lv[0] == cw), None)
    if ref is None or mine is None or ref[1] != mine[1]:
        return None, 'no level to compare'
    ew, eh = (cw + dim - 1) // dim, (ref[1] + dim - 1) // dim
    diff = float(np.abs(pixels(fmt, ref[2], ew, eh) - pixels(fmt, mine[2], ew, eh)).mean())
    if diff > MAX_DIFF:
        return None, 'picture differs (%.1f)' % diff
    off, size = struct.unpack_from('<2I', n, B + 0x30)
    if B + off + size != len(n):
        return None, 'image not last in the file'
    pkg = package(fmt, w, h, [lv[2] for lv in levels])
    d = bytearray(n[:B + off]) + pkg
    struct.pack_into('<8I', d, B + 0x10, fmt, w, h, 1, 1, 0, 0, len(levels) - 1)
    struct.pack_into('<2I', d, B + 0x30, off, len(pkg))
    return bytes(d), '%dx%d -> %dx%d' % (nw, nh, w, h)


def build_textures(arc, ps4, romfs, out, write, log):
    nx = game_files(arc, [romfs], 'textures\\', ARCHIVES.__contains__)
    ps = game_files(arc, ps4, 'textures\\', ARCHIVES.__contains__)
    done = skipped = 0
    reasons = {}
    for k in sorted(ps):
        if k in nx:
            pp, name = ps[k]
            ph = arc.head(pp, name)
            nh = arc.head(*nx[k])
            pw, phh = struct.unpack_from('<2I', ph, B + 0x14)
            nw, nhh = struct.unpack_from('<2I', nh, B + 0x14)
            if pw < nw or phh < nhh or (pw, phh) == (nw, nhh):
                continue
            sno = struct.unpack_from('<i', nh, B)[0]
            if struct.unpack_from('<i', ph, B)[0] != sno:
                why = 'a different SNO'
                d = None
            else:
                d, why = convert_texture(arc.read(pp, name), arc.read(*nx[k]))
            log.write('%s %d %s\n' % (name, sno, why))
            if d is None:
                skipped += 1
                key = why.split(' (')[0]
                reasons[key] = reasons.get(key, 0) + 1
                continue
            if write('Textures/%d.tex' % sno, d):
                done += 1
            if (done + skipped) % 1000 == 0:
                print('  textures: %d' % (done + skipped), flush=True)
    print('textures: %d written, %d left out (%s)' % (
        done, skipped, ', '.join('%s %d' % kv for kv in sorted(reasons.items(), key=lambda kv: -kv[1]))))



def convert_texture_ps4(p, header):
    """A PS4 texture file on its own -> (the file in the Switch's layout, with `header`, its
    own definition and every level the PS4 has, note) or (None, why)."""
    fmt, w, h, faces, depth = struct.unpack_from('<5I', p, B + 0x10)
    if fmt not in FORMATS:
        return None, 'format %d not converted' % fmt
    off, size = struct.unpack_from('<2I', p, B + 0x30)
    if B + off + size != len(p):
        return None, 'image not last in the file'
    if faces == 6:
        cube = ps4_cube(p)
        if cube is None:
            return None, 'cube map not as expected'
        if FORMATS[fmt][0] == 4:
            cube = [[lv for lv in face if lv[0] >= 4 and lv[1] >= 4] for face in cube]
        pkg = package(fmt, w, h, None, faces=[[lv[2] for lv in face] for face in cube])
        d = bytearray(header) + p[B:B + off] + pkg
        struct.pack_into('<8I', d, B + 0x10, fmt, w, h, 6, 1, 0, 0, len(cube[0]) - 1)
        struct.pack_into('<2I', d, B + 0x30, off, len(pkg))
        return bytes(d), 'cube %dx%d' % (w, h)
    if faces != 1:
        return None, '%d faces' % faces
    if depth > 1:               # a colour lookup table: one uncompressed level
        dim, bb, _ = FORMATS[fmt]
        if dim != 1 or struct.unpack_from('<I', p, B + 0x2c)[0] or size != w * h * T._align(depth, 4) * bb:
            return None, 'volume not as expected'
        plain = untile_thick(p[B + off:B + off + size], w, h, depth, bb)
        if fmt == 0:            # B,G,R,A -> the Switch's R,G,B,A
            plain = np.frombuffer(plain, np.uint8).reshape(-1, 4)[:, [2, 1, 0, 3]].tobytes()
        pkg = package(fmt, w, h, [plain], depth)
        d = bytearray(header) + p[B:B + off] + pkg
        struct.pack_into('<2I', d, B + 0x30, off, len(pkg))
        return bytes(d), '%dx%dx%d' % (w, h, depth)
    levels = ps4_levels(p)
    if levels is None:
        return None, 'image size not as expected'
    if FORMATS[fmt][0] == 4:
        levels = [lv for lv in levels if lv[0] >= 4 and lv[1] >= 4]  # 2.7.7 stops at 4x4
    if not levels:
        return None, 'smaller than one block'
    pkg = package(fmt, w, h, [lv[2] for lv in levels])
    d = bytearray(header) + p[B:B + off] + pkg
    struct.pack_into('<8I', d, B + 0x10, fmt, w, h, 1, 1, 0, 0, len(levels) - 1)
    struct.pack_into('<2I', d, B + 0x30, off, len(pkg))
    return bytes(d), '%dx%d' % (w, h)


def build_all_textures(arc, ps4, romfs, out, write, log, locale):
    """Every PS4 texture, for the PS4-only route: each from the PS4's own file."""
    nx, ps = sno_files(arc, ps4, romfs, locale)
    done = skipped = 0
    reasons = {}
    keys = sorted(k for k in ps if k.startswith('textures\\'))
    tick = counter('textures', len(keys))
    for i, k in enumerate(keys, 1):
        tick(i)
        p = arc.read(*ps[k])
        if len(p) < B + 0x38 or p[:4] != b'\xef\xbe\xad\xde':
            d, why = None, 'not a texture file'
        else:
            d, why = convert_texture_ps4(p, switch_header(arc, nx, k, 'textures\\', ps))
        log.write('%s %s\n' % (ps[k][1], why))
        if d is None:
            skipped += 1
            reasons[why] = reasons.get(why, 0) + 1
            continue
        if write(loose_name(ps[k][1], struct.unpack_from('<i', d, B)[0]), d):
            done += 1
    print('all textures: %d written, %d left out (%s)' % (
        done, skipped, ', '.join('%s %d' % kv for kv in sorted(reasons.items(), key=lambda kv: -kv[1]))))

# Files in the PS4's archives that its file list (CoreTOC.dat) leaves out, which the game can
# use: the Xbox One's sheet of button pictures, which the Controller Icons mod shows for the
# Xbox scheme (src/mods/controller_icons.cpp). The Loose Files mod adds what index.txt names
# to the game's list.
UNLISTED = ['Textures\\2DUIFontIcons_XB1.tex']
TEXTURE_SNO = 44  # the decomp's SNOFiles.h


def build_index(arc, ps4, romfs, out, write, log):
    """index.txt: each UNLISTED file the pack has, so the game can find it by name."""
    nx, ps = sno_files(arc, ps4, romfs)
    if 'coretoc.dat' not in ps:
        print('index: no CoreTOC.dat in the PS4 archives')
        return
    listed = {(g, sno) for g, sno, _ in read_toc(arc.read(*ps['coretoc.dat']))}
    lines = []
    for name in UNLISTED:
        k = name.lower()
        if k not in ps:
            log.write('%s not in the archives\n' % name)
            continue
        p = arc.read(*ps[k])
        sno = struct.unpack_from('<i', p, B)[0]
        if (TEXTURE_SNO, sno) in listed:
            continue
        if not write.has(loose_name(ps[k][1], sno)):
            log.write('%s not in the pack (run --all-textures)\n' % name)
            continue
        lines.append('%d %d %s\n' % (TEXTURE_SNO, sno, os.path.splitext(name.split('\\', 1)[1])[0]))
    if lines:
        write('index.txt', ('# Written by tools/ps4/ps4pack.py: files the game\'s list leaves out '
                            '(group, number, name), for the Loose Files mod\n' + ''.join(lines)).encode())
    print('index: %d files the game\'s list leaves out' % len(lines))


# --- data files and materials -----------------------------------------------------------

# Groups whose definitions differ between the PS4 and the Switch: each has its own part or
# is not converted yet.
DIFFERENT = ('textures', 'soundbank', 'particle', 'appearance', 'shaders', 'material', 'ui', 'fonts',
             'stringlist', 'data_d3')
MAT_TEXTURES = 0x20 + 0x4c   # MaterialDefinition.tUberMaterial.serMatTexList {offset, size}
MAT_TEXTURE = 0x20           # MaterialTextureEntry; its snoTex at 0x18


def sno_files(arc, ps4, romfs, locale=None):
    """The Switch's and the PS4's files ({lower name: (archive, name)}), from the archives all
    languages share, and with locale also that language's (its sound banks hold the voices).
    A language's file wins over a shared one of the same name. With --no-switch the Switch's
    are none."""
    if not locale:
        return ({} if NO_SWITCH else game_files(arc, [romfs], '', ARCHIVES.__contains__),
                game_files(arc, ps4, '', ARCHIVES.__contains__))
    names = set(ARCHIVES) | {locale + '_' + a for a in ARCHIVES}
    return ({} if NO_SWITCH else game_files(arc, [romfs], '', names.__contains__, locale),
            game_files(arc, ps4, '', names.__contains__, locale))


def loose_name(name, sno):
    """'Actor\\Foo.acr' -> 'Actor/<sno>.acr', where the Loose Files mod looks for it."""
    folder, rest = name.split('\\', 1)
    return '%s/%d%s' % (folder, sno, os.path.splitext(rest)[1])


def build_data(arc, ps4, romfs, out, write, log):
    if NO_SWITCH:
        print('data: none with --no-switch (the Loose Files mod gives the archives\' files their version as the game reads them)')
        return
    nx, ps = sno_files(arc, ps4, romfs)
    done = 0
    skipped = {}
    for k in sorted(set(nx) & set(ps)):
        if '\\' not in k or k.split('\\')[0] in DIFFERENT:
            continue
        a, b = arc.read(*nx[k]), arc.read(*ps[k])
        if len(b) < B + 4 or b[:4] != b'\xef\xbe\xad\xde' or a[B:] != b[B:]:
            why = 'not a data file' if b[:4] != b'\xef\xbe\xad\xde' else 'differs'
            skipped[why] = skipped.get(why, 0) + 1
            log.write('%s %s\n' % (ps[k][1], why))
            continue
        if write(loose_name(ps[k][1], struct.unpack_from('<i', b, B)[0]), b):
            done += 1
            if done % 20000 == 0:
                print('  data: %d' % done, flush=True)
    print('data: %d written, %d left out (%s)' % (
        done, sum(skipped.values()), ', '.join('%s %d' % kv for kv in sorted(skipped.items()))))


def build_ui(arc, ps4, romfs, out, write, log):
    """Every PS4 UI layout, with the Switch's header (version 480; the PS4's say 479 but are
    laid out the same: most bodies are the Switch's byte for byte). The PS4's own layouts
    are kept where they differ (its buttons, menus and screens of its own)."""
    nx, ps = sno_files(arc, ps4, romfs)
    done = same = 0
    keys = sorted(k for k in ps if k.startswith('ui\\'))
    tick = counter('ui', len(keys))
    for i, k in enumerate(keys, 1):
        tick(i)
        b = arc.read(*ps[k])
        if len(b) < B + 4 or b[:4] != b'\xef\xbe\xad\xde':
            log.write('%s not a data file\n' % ps[k][1])
            continue
        h = switch_header(arc, nx, k, 'ui\\', ps)
        if k in nx and arc.read(*nx[k])[B:] == b[B:]:
            same += 1
        else:
            log.write('%s the PS4\'s own layout\n' % ps[k][1])
        if write(loose_name(ps[k][1], struct.unpack_from('<i', b, B)[0]), h + b[B:]):
            done += 1
    print('ui: %d written, %d of them the same as the Switch\'s' % (done, same))


def convert_material(p, textures, header):
    """The PS4's material with every texture the game lacks taken out, and the given header."""
    d = bytearray(p)
    d[:B] = header
    at, size = struct.unpack_from('<II', d, B + MAT_TEXTURES)
    gone = 0
    for e in range(B + at, B + at + size, MAT_TEXTURE):
        sno = struct.unpack_from('<i', d, e + 0x18)[0]
        if sno != -1 and sno not in textures:
            struct.pack_into('<i', d, e + 0x18, -1)
            gone += 1
    return bytes(d), gone


def build_materials(arc, ps4, romfs, out, write, log):
    nx, ps = sno_files(arc, ps4, romfs)
    have = ps if NO_SWITCH else nx  # with --no-switch, the game's textures are the PS4's (--all-textures)
    textures = {struct.unpack_from('<i', arc.head(*have[k], B + 4), B)[0] for k in have if k.startswith('textures\\')}
    mats = [k for k in sorted(ps) if k.startswith('material\\')]
    version = arc.head(*have[next(k for k in sorted(have) if k.startswith('material\\'))], B)[4:8]
    done = same = 0
    tick = counter('materials', len(mats))
    for i, k in enumerate(mats, 1):
        tick(i)
        p = arc.read(*ps[k])
        n = arc.read(*nx[k]) if k in nx else None
        header = p[:B] if NO_SWITCH else n[:B] if n else b'\xef\xbe\xad\xde' + version + bytes(8)
        d, gone = convert_material(p, textures, header)
        same += d == n
        log.write('%s %d textures taken out%s\n' % (ps[k][1], gone, ', the Switch\'s' if d == n else ''))
        if write(loose_name(ps[k][1], struct.unpack_from('<i', d, B)[0]), d):
            done += 1
    print('materials: %d written, %d of them the same as the Switch\'s' % (done, same))


# Particle: the PS4's lacks the Switch's ParticleQuad array (its pointer and SerializeData),
# 16 bytes at 0x290, so the PS4's struct is 0x2b0 bytes and the Switch's 0x2c0.
PARTICLE_QUADS = 0x290
PARTICLE_PS4_SIZE = 0x2b0


def load_types(path):
    """The 2.7.7 type tables D3_DUMP_TYPES writes: {name: {size, fields}}.

    A few names belong to two types (Monster is both the monster file and a small struct
    inside it, at offset 36). By name the first registered wins, and which that is depends
    on the platform's start-up order; a field naming such a type is pointed at the exact one
    by the descriptor address in its raw words (ptDataType at 0x08, ptAuxDataType at 0x38),
    which is also kept under its "name@address" key."""
    import collections
    import json
    dump = json.load(open(path))
    names = collections.Counter(v['name'] for v in dump.values())
    by_address = {}
    for key, v in dump.items():
        try:
            by_address[int(key.rsplit('@', 1)[1], 16)] = key
        except (IndexError, ValueError):
            pass

    def exact(name, raw, word):
        if names.get(name, 0) < 2 or len(raw) < word + 2:
            return name
        return by_address.get(raw[word] | raw[word + 1] << 32, name)

    types = {}
    for key, v in dump.items():
        fs = [dict(f, type=exact(f['type'], f['raw'], 2), aux=exact(f['aux'], f['raw'], 14))
              for f in v['fields'] if f['type'] != 'DT_NULL']
        t = {'size': v['fields'][-1]['offset'], 'fields': fs}
        types.setdefault(v['name'], t)
        if names[v['name']] > 1:
            types[key] = t
    return types


def shift_offsets(d, types, tname, at, shift, start, done):
    """Adds shift to every serialized-data offset at or past start in the tname struct at
    d[B + at], and in everything it holds. Two arrays may share one block: each struct is
    visited once."""
    t = types.get(tname)
    if not t or (tname, at) in done:
        return
    done.add((tname, at))
    for f in t['fields']:
        o = at + f['offset']
        if f['type'] == 'DT_VARIABLEARRAY':
            off, size = struct.unpack_from('<II', d, B + o + f['ser'])
            if off >= start:
                off += shift
                struct.pack_into('<I', d, B + o + f['ser'], off)
            e = types[f['aux']]['size'] if f['aux'] in types else 0
            for i in range(size // e if e else 0):
                shift_offsets(d, types, f['aux'], off + i * e, shift, start, done)
        elif f['type'] == 'DT_FIXEDARRAY' and f['aux'] in types:
            for i in range(f['count']):
                shift_offsets(d, types, f['aux'], o + i * types[f['aux']]['size'], shift, start, done)
        elif f['type'] in types:
            shift_offsets(d, types, f['type'], o, shift, start, done)


def convert_particle(p, types, header):
    d = bytearray(header) + p[B:B + PARTICLE_QUADS] + bytes(16) + p[B + PARTICLE_QUADS:]
    shift_offsets(d, types, 'Particle', 0, 16, PARTICLE_PS4_SIZE, set())
    return bytes(d)


def switch_header(arc, nx, k, prefix, ps):
    """The Switch's header for k: its own copy's, or the group's version with no hash. With
    --no-switch, the PS4's own: the Loose Files mod gives it the game's version as it reads it."""
    if NO_SWITCH:
        return arc.head(*ps[k], B)
    if k in nx:
        return arc.head(*nx[k], B)
    some = next(n for n in sorted(nx) if n.startswith(prefix))
    return b'\xef\xbe\xad\xde' + arc.head(*nx[some], B)[4:8] + bytes(8)


def build_particles(arc, ps4, romfs, out, write, log, types):
    nx, ps = sno_files(arc, ps4, romfs)
    done = same = 0
    keys = sorted(k for k in ps if k.startswith('particle\\'))
    tick = counter('particles', len(keys))
    for i, k in enumerate(keys, 1):
        tick(i)
        d = convert_particle(arc.read(*ps[k]), types, switch_header(arc, nx, k, 'particle\\', ps))
        if k in nx:
            n = arc.read(*nx[k])
            off, size = struct.unpack_from('<II', n, B + PARTICLE_QUADS + 8)
            if size:   # compare without the Switch's quads, which sit at the end
                n = bytearray(n[:B + off].rstrip(b'\0'))
                struct.pack_into('<II', n, B + PARTICLE_QUADS + 8, 0, 0)
            same += d.rstrip(b'\0') == bytes(n).rstrip(b'\0')
        if write(loose_name(ps[k][1], struct.unpack_from('<i', d, B)[0]), d):
            done += 1
    print('particles: %d written, %d of them the same as the Switch\'s but for its trimmed quads' % (done, same))


# Appearance: the vertex streams the type tables do not describe as arrays, by the type and
# offset of their SerializeData: (PS4 bytes a vertex, the byte ranges kept, the offsets of
# colours to turn from B,G,R,A to R,G,B,A in the kept vertex).
MODEL_STREAMS = {
    ('Appearance', 0x210): (2, None, ()),                       # indices, by SubObject
    ('Appearance', 0x218): (40, [(0, 32)], ()),                 # FatVertex, by SubObject
    ('SubObject', 0xb0): (36, [(0, 12), (20, 36)], (12, 16)),   # rigid packed vertices
    ('SkinningInfo', 0x28): (44, [(0, 12), (20, 44)], (12,)),   # skinned packed vertices
    ('SkinningInfo', 0x40): (2, None, ()),                      # their indices
}


def model_blocks(d, types, tname, at, out, done):
    """Every serialized block under the tname struct at d[B + at]:
    out[SerializeData offset] = (block offset, size, element type or stream)."""
    t = types.get(tname)
    if not t or (tname, at) in done:
        return
    done.add((tname, at))
    for (st, so), spec in MODEL_STREAMS.items():
        if st == tname:
            off, size = struct.unpack_from('<II', d, B + at + so)
            out[at + so] = (off, size, spec)
    for f in t['fields']:
        o = at + f['offset']
        if f['type'] in ('DT_VARIABLEARRAY', 'DT_TAGMAP'):
            off, size = struct.unpack_from('<II', d, B + o + f['ser'])
            out[o + f['ser']] = (off, size, f['aux'])
            e = types[f['aux']]['size'] if f['type'] == 'DT_VARIABLEARRAY' and f['aux'] in types else 0
            for i in range(size // e if e else 0):
                model_blocks(d, types, f['aux'], off + i * e, out, done)
        elif f['type'] == 'DT_FIXEDARRAY' and f['aux'] in types:
            for i in range(f['count']):
                model_blocks(d, types, f['aux'], o + i * types[f['aux']]['size'], out, done)
        elif f['type'] in types:
            model_blocks(d, types, f['type'], o, out, done)


def convert_model(p, types, header):
    """The PS4's Appearance in the Switch's layout: each serialized block in the same order,
    the vertex streams converted, every offset moved to the block's new place."""
    found = {}
    model_blocks(p, types, 'Appearance', 0, found, set())
    blocks = {}
    for off, size, spec in found.values():
        if size:
            if blocks.get(off, (size,))[0] != size:
                raise ValueError('the block at 0x%x is named with two sizes' % off)
            blocks[off] = (size, spec)
    body = bytearray(p[B:B + types['Appearance']['size']])
    moved = {}
    for off in sorted(blocks):
        size, spec = blocks[off]
        data = p[B + off:B + off + size]
        if isinstance(spec, tuple) and spec[1]:
            step, keep, colours = spec
            if size % step:
                raise ValueError('the stream at 0x%x is not a whole number of vertices' % off)
            out = bytearray()
            for i in range(0, size, step):
                v = bytearray(b''.join(data[i + a:i + z] for a, z in keep))
                for c in colours:
                    v[c], v[c + 2] = v[c + 2], v[c]
                out += v
            data = bytes(out)
        at = (len(body) + 7) & ~7
        body += bytes(at - len(body))
        moved[off] = (at, len(data))
        body += data
    starts = sorted(blocks)
    for so, (off, size, spec) in found.items():
        # a SerializeData inside a block moves with it
        i = bisect.bisect_right(starts, so) - 1
        host = starts[i] if i >= 0 and so < starts[i] + blocks[starts[i]][0] else None
        at = moved[host][0] + so - host if host is not None else so
        struct.pack_into('<II', body, at, *(moved[off] if size else (off, 0)))
    return bytes(header) + bytes(body)


def build_models(arc, ps4, romfs, out, write, log, types):
    nx, ps = sno_files(arc, ps4, romfs)
    done = 0
    failed = {}
    keys = sorted(k for k in ps if k.startswith('appearance\\'))
    tick = counter('models', len(keys))
    for i, k in enumerate(keys, 1):
        tick(i)
        try:
            d = convert_model(arc.read(*ps[k]), types, switch_header(arc, nx, k, 'appearance\\', ps))
        except (ValueError, struct.error) as e:
            log.write('%s left out: %s\n' % (ps[k][1], e))
            failed[str(e).split(' at ')[0]] = failed.get(str(e).split(' at ')[0], 0) + 1
            continue
        if write(loose_name(ps[k][1], struct.unpack_from('<i', d, B)[0]), d):
            done += 1
    print('models: %d written, %d left out%s' % (done, sum(failed.values()),
          ' (%s)' % ', '.join('%s %d' % kv for kv in failed.items()) if failed else ''))



def compile_frag(path, log):
    """Compiles a hand-written GLSL pixel shader to <path without .frag>.spv for the Vulkan
    renderer, with glslangValidator (D3_GLSLANG, else PATH; it comes with the Vulkan SDK), if
    there is one; otherwise says how."""
    out = path[:-len('.frag')] + '.spv'
    glslang = next((g for g in (os.environ.get('D3_GLSLANG'), shutil.which('glslangValidator'), shutil.which('glslang'))
                    if g), None)
    if not glslang:
        print('shaders: no glslangValidator for the Vulkan renderer; compile %s with: '
              'glslangValidator -V --target-env vulkan1.3 -S frag %s -o %s' % (path, path, out))
        return
    r = subprocess.run([glslang, '-V', '--quiet', '--target-env', 'vulkan1.3', '-S', 'frag', path, '-o', out],
                       capture_output=True, text=True)
    if r.returncode:
        log.write('%s does not compile: %s\n' % (path, (r.stdout + r.stderr).strip()))
        print('shaders: %s does not compile (see the log)' % path)


def build_shaders(arc, ps4, romfs, out, write, log, programs, own=False):
    """The shader files with the PS4's programs (tools/ps4shader/direct.py), and each program
    with its plan in `programs` for the translator. A file whose programs cannot all be
    converted stays the Switch's. With `own`, the passes the game draws another way get
    hand-written pixel shaders (direct.AUTHORED), written to `programs` as <hash>.metal."""
    sys.path.insert(0, os.path.join(REPO, 'tools', 'ps4shader'))
    import direct  # noqa: E402
    nx, ps = sno_files(arc, ps4, romfs)
    os.makedirs(programs, exist_ok=True)
    converted = {}              # name -> (file, programs)
    kept = {}                   # why -> count
    switch_programs = set()     # hashes of the programs in the files of direct.OTHER_WAY
    keys = sorted(k for k in ps if k.startswith('shaders\\') and k.endswith('.shd'))
    tick = counter('shaders', len(keys))
    for i, k in enumerate(keys, 1):
        tick(i)
        data = arc.read(*ps[k])
        skipped = []
        try:
            converted[k] = direct.convert(data, switch_header(arc, nx, k, 'shaders\\', ps), k, own, skipped)
            for e in skipped:
                log.write('%s: a stage is not drawn: %s\n' % (ps[k][1], e))
                why = 'not drawn: ' + e.split(': ', 1)[-1].split(' (')[0]
                kept[why] = kept.get(why, 0) + 1
        except (ValueError, struct.error) as e:
            log.write('%s stays the Switch\'s: %s\n' % (ps[k][1], e))
            why = str(e).split(': ', 1)[-1].split(' (')[0]
            kept[why] = kept.get(why, 0) + 1
            if isinstance(e, direct.Elsewhere):
                switch_programs |= direct.program_hashes(data)
    # The game draws FXAA with another file's vertex shader (direct.Elsewhere): a file sharing a
    # program with one of direct.OTHER_WAY stays the Switch's too.
    for k in [k for k, (d, progs) in converted.items() if any(p[0] in switch_programs for p in progs)]:
        log.write('%s stays the Switch\'s: it shares a program with a pass the game draws another way\n' % ps[k][1])
        kept['shares a program with one of those'] = kept.get('shares a program with one of those', 0) + 1
        del converted[k]
    done = 0
    hashes = set()
    authored = set()
    for k, (d, progs) in sorted(converted.items()):
        for h, gnm, lines, stage in progs:
            name = '%016x' % h
            if lines is None:           # a hand-written one (direct.AUTHORED): Metal source
                with open(os.path.join(programs, name + '.metal'), 'wb') as f:
                    f.write(gnm)
                # and its GLSL for the Vulkan renderer, compiled when glslang is at hand
                frag, line = direct.authored_vulkan(gnm)
                with open(os.path.join(programs, name + '.frag'), 'wb') as f:
                    f.write(frag)
                with open(os.path.join(programs, name + '.vk'), 'w') as f:
                    f.write(line + '\n')
                if name not in authored:
                    authored.add(name)
                    compile_frag(os.path.join(programs, name + '.frag'), log)
            elif name not in hashes:
                hashes.add(name)
                with open(os.path.join(programs, name + '.gnm'), 'wb') as f:
                    f.write(gnm)
                with open(os.path.join(programs, name + '.plan'), 'w') as f:
                    f.write('\n'.join(['# %s %s' % (ps[k][1], stage)] + lines) + '\n')
        if write(loose_name(ps[k][1], struct.unpack_from('<i', d, B)[0]), d):
            done += 1
    print('shaders: %d written with %d PS4 programs (in %s); %d %s%s' % (
        done, len(hashes), programs, sum(kept.values()), 'have a stage left out' if own else 'stay the Switch\'s',
        ' (%s)' % ', '.join('%s %d' % kv for kv in sorted(kept.items())) if kept else ''))

# Sound banks: FSB5 files, one per sample of a bank (SoundBank/<bank>/<index>.fsb), and the
# bank's definition (SoundBank/<bank>.sbk), whose SoundSample list gives each file's size.
FSB_RATES = [4000, 8000, 11000, 11025, 16000, 22050, 24000, 32000, 44100, 48000, 96000]
FSB_CHANNELS = [1, 2, 6, 8]
FSB_AT9, FSB_PCM16 = 13, 2
AT9_GUID = bytes.fromhex('d242e147ba368d4d88fc61654f8c836c')
AT9_DELAY = 256          # samples the ATRAC9 decoder gives before the sound starts
SBK_SAMPLES = 0x0c       # SoundBankDefinition.serSoundSamples, from the body
SBK_SAMPLE = 0x10        # SoundSample; dwSampleSize at 0x0c


def fsb_parse(b):
    version, count, hsize, nsize, dsize, codec = struct.unpack_from('<6I', b, 4)
    base = 0x40 if version == 0 else 0x3c
    at, samples = base, []
    for _ in range(count):
        a, w = struct.unpack_from('<II', b, at)
        at += 8
        s = {'a': a, 'rate': FSB_RATES[(a >> 1) & 15], 'channels': FSB_CHANNELS[(a >> 5) & 3],
             'offset': (((w & 3) << 25) | (a >> 7)) << 5, 'frames': w >> 2, 'chunks': []}
        more = a & 1
        while more:
            c = struct.unpack_from('<I', b, at)[0]
            n = (c >> 1) & 0xffffff
            s['chunks'].append((c >> 25, b[at + 4:at + 4 + n]))
            at += 4 + n
            more = c & 1
        for kind, v in s['chunks']:
            if kind == 1:
                s['channels'] = v[0]
            elif kind == 2:
                s['rate'] = struct.unpack_from('<I', v)[0]
        samples.append(s)
    start = base + hsize + nsize
    for i, s in enumerate(samples):
        end = samples[i + 1]['offset'] if i + 1 < count else dsize
        s['data'] = b[start + s['offset']:start + end]
    return {'codec': codec, 'samples': samples, 'names': b[base + hsize:base + hsize + nsize], 'head': b[:0x3c]}


def at9_wave(s):
    """One ATRAC9 sample as a WAV file ffmpeg reads."""
    config = dict(s['chunks'])[9]
    block = struct.unpack_from('<I', config)[0]
    ch = s['channels']
    fmt = (struct.pack('<HHIIHHHHI', 0xfffe, ch, s['rate'], 0, block, 0, 34, 256, 4 if ch == 1 else 3)
           + AT9_GUID + struct.pack('<I', 1) + config[4:8] + bytes(4))

    def riff(kind, v):
        return kind + struct.pack('<I', len(v)) + v + bytes(len(v) & 1)
    return riff(b'RIFF', b'WAVE' + riff(b'fmt ', fmt) + riff(b'fact', struct.pack('<III', s['frames'], 0, 0))
                + riff(b'data', s['data']))


def at9_trim(s, pcm):
    """The decoded sample with its encoder delay skipped, cut to its frame count."""
    frame = 2 * s['channels']
    pcm = pcm[AT9_DELAY * frame:(AT9_DELAY + s['frames']) * frame]
    if len(pcm) != s['frames'] * frame:
        raise ValueError('decoded %d frames of %d' % (len(pcm) // frame, s['frames']))
    return pcm


def at9_decode(s, ffmpeg):
    """One ATRAC9 sample as 16-bit PCM."""
    pcm = subprocess.run([ffmpeg, '-v', 'error', '-f', 'wav', '-i', 'pipe:0', '-f', 's16le', 'pipe:1'],
                         input=at9_wave(s), capture_output=True, check=True).stdout
    return at9_trim(s, pcm)


def at9_decode_many(samples, ffmpeg):
    """Many ATRAC9 samples as 16-bit PCM, decoded by one ffmpeg: starting ffmpeg takes far
    longer than decoding a sample (most are a second or two), above all on Windows. The
    samples go through files in a temporary folder, named short so the command line stays
    well inside Windows' limit. If that ffmpeg fails, each sample is decoded on its own, so
    one bad sample leaves out only itself. Returns a PCM or an exception for each sample."""
    if not samples:
        return []
    with tempfile.TemporaryDirectory(prefix='at9-') as d:
        cmd = [ffmpeg, '-v', 'error', '-nostdin', '-y']
        for i, s in enumerate(samples):
            with open(os.path.join(d, '%d.wav' % i), 'wb') as f:
                f.write(at9_wave(s))
            cmd += ['-f', 'wav', '-i', '%d.wav' % i]
        for i in range(len(samples)):
            cmd += ['-map', '%d:a' % i, '-f', 's16le', '%d.pcm' % i]
        if subprocess.run(cmd, cwd=d, capture_output=True).returncode == 0:
            out = []
            for i, s in enumerate(samples):
                try:
                    with open(os.path.join(d, '%d.pcm' % i), 'rb') as f:
                        out.append(at9_trim(s, f.read()))
                except (OSError, ValueError) as e:
                    out.append(e)
            return out
    out = []
    for s in samples:
        try:
            out.append(at9_decode(s, ffmpeg))
        except (ValueError, subprocess.CalledProcessError, KeyError, struct.error) as e:
            out.append(e)
    return out


def fsb_pcm16(bank, pcms):
    """The bank as FSB5 version 1, codec 2: the same names and chunks but the ATRAC9 config,
    each sample's data on a 32-byte boundary (FSB5 counts offsets in 32-byte units)."""
    heads, data = b'', b''
    for s, pcm in zip(bank['samples'], pcms):
        data += bytes(-len(data) % 32)
        unit = len(data) >> 5
        chunks = [(k, v) for k, v in s['chunks'] if k != 9]
        a = (s['a'] & 0x7e) | int(bool(chunks)) | ((unit & 0x1ffffff) << 7)
        heads += struct.pack('<II', a, (len(pcm) // (2 * s['channels'])) << 2 | unit >> 25)
        for j, (k, v) in enumerate(chunks):
            heads += struct.pack('<I', k << 25 | len(v) << 1 | int(j < len(chunks) - 1)) + v
        data += pcm
    head = bytearray(bank['head'])
    struct.pack_into('<6I', head, 4, 1, len(bank['samples']), len(heads), len(bank['names']), len(data), FSB_PCM16)
    return bytes(head) + heads + bank['names'] + data


def convert_banks(files, ffmpeg):
    """[(key, converted bank or None, error)] for [(key, bank file)], their ATRAC9 samples
    decoded together (at9_decode_many). Banks not in ATRAC9 (a few are the Switch's own
    Vorbis) are kept as they are."""
    parsed, samples = [], []
    for k, p in files:
        try:
            bank = fsb_parse(p)
            if bank['codec'] == FSB_AT9:
                if any(9 not in dict(s['chunks']) for s in bank['samples']):
                    raise KeyError('a sample has no ATRAC9 config')
                samples += bank['samples']
            parsed.append((k, p, bank, None))
        except (KeyError, struct.error, IndexError) as e:
            parsed.append((k, p, None, e))
    pcms = iter(at9_decode_many(samples, ffmpeg))
    out = []
    for k, p, bank, e in parsed:
        if e is not None:
            out.append((k, None, e))
        elif bank['codec'] != FSB_AT9:
            out.append((k, p, None))
        else:
            got = [next(pcms) for _ in bank['samples']]
            bad = [x for x in got if isinstance(x, Exception)]
            out.append((k, None, bad[0]) if bad else (k, fsb_pcm16(bank, got), None))
    return out


def build_soundbanks(arc, ps4, romfs, out, write, log, ffmpeg, locale):
    import concurrent.futures
    nx, ps = sno_files(arc, ps4, romfs, locale)
    banks = {}
    for k in sorted(k for k in ps if k.startswith('soundbank\\') and k.endswith('.fsb')):
        banks.setdefault(k.rsplit('\\', 1)[0], []).append(k)
    done = failed = 0
    sizes = {}

    # The archives are read here (their reads seek a shared file); ffmpeg runs in the pool,
    # each job a group of banks for one ffmpeg, a batch of jobs at a time so the decoded
    # banks do not pile up in memory.
    todo = [k for ks in banks.values() for k in ks]
    tick = counter('sound banks', len(todo))
    group, workers = 48, max(1, (os.cpu_count() or 4) - 1)
    with concurrent.futures.ThreadPoolExecutor(workers) as pool:
        for at in range(0, len(todo), 2 * workers * group):
            batch = [(k, arc.read(*ps[k])) for k in todo[at:at + 2 * workers * group]]
            jobs = [batch[i:i + group] for i in range(0, len(batch), group)]
            for k, d, e in (r for rs in pool.map(lambda j: convert_banks(j, ffmpeg), jobs) for r in rs):
                if d is None:
                    failed += 1
                    log.write('%s left out: %s\n' % (ps[k][1], e))
                    continue
                if write(ps[k][1].replace('\\', '/'), d):
                    done += 1
                    sizes[k] = len(d)
            tick(at + len(batch))
    # Each bank's definition, with the sizes of the files written. Every bank's: those whose
    # samples are Ogg files (music, ambience; played as they are) or that have none need only
    # the Switch's header.
    defs = 0
    for k in sorted(k for k in ps if k.startswith('soundbank\\') and k.endswith('.sbk')):
        ks = banks.get(k[:-4], [])
        d = bytearray(switch_header(arc, nx, k, 'soundbank\\', ps) + arc.read(*ps[k])[B:])
        at, size = struct.unpack_from('<II', d, B + SBK_SAMPLES)
        for f in ks:
            i = int(os.path.splitext(f.rsplit('\\', 1)[1])[0])
            if f in sizes and i < size // SBK_SAMPLE:
                struct.pack_into('<I', d, B + at + i * SBK_SAMPLE + 0x0c, sizes[f])
        if write(loose_name(ps[k][1], struct.unpack_from('<i', d, B)[0]), bytes(d)):
            defs += 1
    print('sound banks: %d files written, %d left out; %d bank definitions' % (done, failed, defs))


# --- string lists -----------------------------------------------------------------------

# StringListDefinition (X/Common/Definitions/StringListDefinition.h), from the start of the
# body: its StringTableEntry array's SerializeData at 0x18; each entry is 24 bytes, the text's
# SerializeData at 8 and the label's hash (XHashKey) at 0x10. The texts follow the array, each
# once and padded to 8 bytes.
STL_ENTRIES = 0x18
STL_ENTRY = 24
# Labels the game asks for that a PS4 string list keeps under another label:
# {list: [(the game's label hash, the PS4's label hash)]}, as XHashKey (h = h * 33 + c). The
# first-run autosave notice (UIConsoleStartupFlow.cpp) asks ConsoleUI for
# AutosaveWarningScreenText_Switch; the PS4's is AutosaveWarningScreenText_PS4.
STRING_ALIASES = {'consoleui': [(0x28368814, 0xaa2967f9)]}


def stl_entries(b):
    """A string list's body -> [(label hash, text bytes with its NUL)]."""
    off, size = struct.unpack_from('<II', b, STL_ENTRIES)
    out = []
    for e in range(off, off + size - size % STL_ENTRY, STL_ENTRY):
        to, ts = struct.unpack_from('<II', b, e + 8)
        out.append((struct.unpack_from('<I', b, e + 0x10)[0], bytes(b[to:to + ts])))
    return out


def stl_build(head, body, entries):
    """The string list with these entries: body's fixed part, the array, then the texts."""
    off = struct.unpack_from('<I', body, STL_ENTRIES)[0] or STL_ENTRIES + 16
    fixed = bytearray(body[:off])
    struct.pack_into('<II', fixed, STL_ENTRIES, off, len(entries) * STL_ENTRY)
    table = bytearray()
    texts = bytearray()
    at = off + len(entries) * STL_ENTRY
    at += -at % 8
    where = {}  # each text once: entries with the same text share it, as the game's tools write them
    for h, t in entries:
        if t not in where:
            texts += b'\0' * (-(at + len(texts)) % 8)
            where[t] = at + len(texts)
            texts += t
        table += struct.pack('<QIIII', 0, where[t], len(t), h, 0)
    pad = b'\0' * (-(off + len(table)) % 8)
    return bytes(head) + bytes(fixed) + bytes(table) + pad + bytes(texts)


def build_strings(arc, ps4, romfs, out, write, log):
    """Each string list in STRING_ALIASES, for each of the PS4's languages, with the game's
    labels added: StringList/<locale>/<sno>.stl."""
    done = 0
    for locale in FONT_LOCALES:
        mine = locale.lower() + '_'
        ps = game_files(arc, ps4, 'stringlist\\', lambda a: a in ARCHIVES or a.lower().startswith(mine), locale)
        for name, aliases in sorted(STRING_ALIASES.items()):
            k = 'stringlist\\%s.stl' % name
            if k not in ps:
                log.write('%s %s: no such string list\n' % (locale, name))
                continue
            d = arc.read(*ps[k])
            entries = stl_entries(d[B:])
            have = dict(entries)
            added = [(game, have[theirs]) for game, theirs in aliases if game not in have and theirs in have]
            log.write('%s %s: %d labels added\n' % (locale, ps[k][1], len(added)))
            if added and write('StringList/%s/%d.stl' % (locale, struct.unpack_from('<i', d, B)[0]),
                               stl_build(d[:B], d[B:], entries + added)):
                done += 1
    print('strings: %d string lists written (%s)' % (done, ', '.join(FONT_LOCALES)))


# --- fonts ------------------------------------------------------------------------------

# FontDefinition (X/Client/Definitions/FontDefinition.h), from the start of the body.
FONT_FIXED = 0xd8
FONT_TEXTURE = 0x28           # FontConsoleTexture
FONT_POINT = 0x58             # FontPointSizeData
FONT_CHAR = 0x18              # FontChar
FONT_LOCALES = ('enUS', 'esMX', 'frFR')
PS4_FONT_SETS = 0x18          # the PS4's sets: 1080 lines (1 << 3) and 2160 (1 << 4)


def ps4_font_alone(p):
    """The PS4's font with no glyph sets, standing in for the Switch's with --no-switch: the
    merged font then holds only the PS4's sets, the 1080-line ones also used below 1080 lines."""
    d = bytearray(p)
    struct.pack_into('<2I', d, B + 0xb8, 0, 0)
    return bytes(d)


def merge_font(p, n, widen=False):
    """PS4 and Switch font files -> (the Switch's with the PS4's 1080- and 2160-line sets
    added, note) or (None, why).

    A font holds sets of ready-made glyphs, each for a display height (dwResolutionFlags):
    the Switch's are for 720 and 900 lines, the PS4's for 1080 and 2160. The game draws text
    from the set for the height it draws at (FontDefinition.cpp), so the merged font keeps the
    Switch's sets and adds the PS4's: their atlases (8-bit images, untiled as the textures
    are and written as NVN packages) after the Switch's in the texture table, their point
    sizes merged into the Switch's in size order (the lookup walks them in order), each glyph's
    texture index moved past the Switch's atlases. The Switch's header and font-wide fields
    are kept."""
    pb, nb = p[B:], n[B:]
    if struct.unpack_from('<i', pb, 0)[0] != struct.unpack_from('<i', nb, 0)[0]:
        return None, 'a different SNO'
    if pb[0xc:0xa8] != nb[0xc:0xa8]:
        return None, 'the font-wide fields differ'

    def tables(b):
        to, _ = struct.unpack_from('<2I', b, 0xa8)
        nt, npt = struct.unpack_from('<2I', b, 0xb8)
        po, _ = struct.unpack_from('<2I', b, 0xc0)
        return ([bytearray(b[to + i * FONT_TEXTURE:to + (i + 1) * FONT_TEXTURE]) for i in range(nt)],
                [bytearray(b[po + i * FONT_POINT:po + (i + 1) * FONT_POINT]) for i in range(npt)])
    ntex, npts = tables(nb)
    ptex, ppts = tables(pb)
    def sets(texs, pts):  # dwResolutionFlags of each atlas and each point size
        return [struct.unpack_from('<I', t, 0)[0] for t in texs] + [struct.unpack_from('<I', pt, 0x20)[0] for pt in pts]
    if any(f & PS4_FONT_SETS for f in sets(ntex, npts)):
        return None, 'the Switch font already has 1080- or 2160-line sets'
    if any(f & ~PS4_FONT_SETS for f in sets(ptex, ppts)):
        return None, 'the PS4 font has sets other than 1080 and 2160 lines'

    blobs = []                  # (record, field offset, bytes): SerializeData to relocate

    for t in ntex:
        do, ds = struct.unpack_from('<2I', t, 0x10)
        fo, fs = struct.unpack_from('<2I', t, 0x20)
        blobs += [(t, 0x10, nb[do:do + ds]), (t, 0x20, nb[fo:fo + fs])]
    for t in ptex:
        _, fmt, w, h, do, ds = struct.unpack_from('<6I', t, 0)
        fo, fs = struct.unpack_from('<2I', t, 0x20)
        if fmt != 23 or ds != ((w + 7) // 8) * ((h + 7) // 8) * 64:
            return None, 'an atlas not as expected (format %d, %dx%d, %d bytes)' % (fmt, w, h, ds)
        blobs += [(t, 0x10, package(23, w, h, [untile(pb[do:do + ds], w, h, 1)])), (t, 0x20, pb[fo:fo + fs])]
    if widen:   # no Switch sets: the 1080-line ones serve every smaller height (SD, HD, PAL, 900)
        for rec, at in [(t, 0) for t in ptex] + [(pt, 0x20) for pt in ppts]:
            f, = struct.unpack_from('<I', rec, at)
            if f & (1 << 3):
                struct.pack_into('<I', rec, at, f | 0x27)

    def point_blobs(pt, b, shift):
        nch = struct.unpack_from('<I', pt, 0x24)[0]
        co, cs = struct.unpack_from('<2I', pt, 0x28)
        if cs != nch * FONT_CHAR:
            raise ValueError('a glyph table not as expected')
        chars = bytearray(b[co:co + cs])
        if shift:
            for i in range(nch):  # a glyph with no image (INVALID_SNO) has index -1
                idx, = struct.unpack_from('<h', chars, i * FONT_CHAR + 0x10)
                if idx >= 0:
                    struct.pack_into('<h', chars, i * FONT_CHAR + 0x10, idx + shift)
        ko, ks = struct.unpack_from('<2I', pt, 0x40)
        kerning.append((pt, b[ko:ko + ks]))
        return [(pt, 0x28, bytes(chars))]
    # The kerning tables are not read on their own (sFontConsoleDefinitionForceLoad reads only
    # the glyph tables): they must lie in the part read in one go, before dwCustomDataOffset,
    # as the PS4's and the Switch's have them, right after the point sizes. Past it, the
    # game's kerning pointer ran off what it had read (a crash drawing the waypoint map).
    kerning = []
    try:
        for pt in npts:
            blobs += point_blobs(pt, nb, 0)
        for pt in ppts:
            blobs += point_blobs(pt, pb, len(ntex))
    except ValueError as e:
        return None, str(e)

    textures = ntex + ptex
    points = sorted(npts + ppts, key=lambda pt: struct.unpack_from('<f', pt, 0x54)[0])
    to = FONT_FIXED
    po = to + len(textures) * FONT_TEXTURE
    inline = bytearray()
    for pt, blob in kerning:
        struct.pack_into('<2I', pt, 0x40, (po + len(points) * FONT_POINT + len(inline)) if blob else 0, len(blob))
        inline += blob
    at = po + len(points) * FONT_POINT + len(inline)   # dwCustomDataOffset: the part read in one go
    body = bytearray(nb[:FONT_FIXED])
    struct.pack_into('<2I', body, 0xa8, to, len(textures) * FONT_TEXTURE)
    struct.pack_into('<2I', body, 0xb8, len(textures), len(points))
    struct.pack_into('<2I', body, 0xc0, po, len(points) * FONT_POINT)
    struct.pack_into('<I', body, 0xd0, at)
    data = bytearray()
    for rec, field, blob in blobs:
        if blob:
            data += b'\0' * (-(at + len(data)) % 16)
            struct.pack_into('<2I', rec, field, at + len(data), len(blob))
            data += blob
        else:
            struct.pack_into('<2I', rec, field, 0, 0)
    for t in textures:
        body += t
    for pt in points:
        body += pt
    body += inline
    body += data
    return bytes(n[:B]) + bytes(body), '%d+%d atlases, %d+%d point sizes' % (len(ntex), len(ptex), len(npts), len(ppts))


def build_fonts(arc, ps4, romfs, out, write, log):
    """Each font, merged, for each of the PS4's languages as Font/<locale>/<sno>.fnt (the
    loose folder's copy for one language; the game's localized fonts share one number)."""
    nx = {} if NO_SWITCH else game_files(arc, [romfs], 'font\\', ARCHIVES.__contains__)
    done = skipped = 0
    for locale in FONT_LOCALES:
        mine = locale.lower() + '_'
        ps = game_files(arc, ps4, 'font\\', lambda a: a in ARCHIVES or a.lower().startswith(mine), locale)
        for k in sorted(ps):
            if NO_SWITCH:
                src = ps[k]
                n = ps4_font_alone(arc.read(*src))
            else:
                src = nx.get('%s|%s' % (k, locale.lower())) or nx.get(k)
                if src is None:
                    continue
                n = arc.read(*src)
            d, why = merge_font(arc.read(*ps[k]), n, NO_SWITCH)
            log.write('%s %s %s\n' % (locale, ps[k][1], why))
            if d is None:
                skipped += 1
                continue
            folder = src[1].split('\\')[0]
            if write('%s/%s/%d.fnt' % (folder, locale, struct.unpack_from('<i', n, B)[0]), d):
                done += 1
    print('fonts: %d written (%s), %d left out' % (done, ', '.join(FONT_LOCALES), skipped))


# --- cutscenes --------------------------------------------------------------------------

def ogg_streams(data):
    """[(serial, kind)] of an Ogg file's streams in order; kind is theora, vorbis or other."""
    out, i = [], 0
    while True:
        i = data.find(b'OggS', i)
        if i < 0 or i + 27 > len(data):
            return out
        flags, serial, nseg = data[i + 5], int.from_bytes(data[i + 14:i + 18], 'little'), data[i + 26]
        if not flags & 2:
            return out
        body = data[i + 27 + nseg:i + 27 + nseg + 8]
        out.append((serial, 'theora' if body[1:7] == b'theora' else 'vorbis' if body[1:7] == b'vorbis' else 'other'))
        i += 27 + nseg + sum(data[i + 27:i + 27 + nseg])


def picture_size(data):
    """The Theora picture's (width, height)."""
    i = data.find(b'\x80theora')
    return struct.unpack_from('>I', data, i + 14)[0] >> 8, struct.unpack_from('>I', data, i + 17)[0] >> 8


def sound_format(data):
    """The first Vorbis track's (channels, nominal bit rate)."""
    i = data.find(b'\x01vorbis')
    return data[i + 11], struct.unpack_from('<i', data, i + 20)[0]


def remux(picture_from, tracks, dst):
    """An Ogg film from the picture of one file and sound tracks taken in order from
    [(file, track number)]."""
    files = [picture_from] + sorted({f for f, _ in tracks} - {picture_from})
    cmd = ['ffmpeg', '-v', 'error', '-y']
    for f in files:
        cmd += ['-i', f]
    cmd += ['-map', '0:v:0']
    for f, n in tracks:
        cmd += ['-map', '%d:a:%d' % (files.index(f), n)]
    subprocess.run(cmd + ['-c', 'copy', '-f', 'ogg', dst], check=True)


def build_cutscenes(arc, ps4, romfs, out, write, log, locale, video, sound):
    prefix = 'data_d3\\locale\\%s\\cutscenes\\' % locale.lower()
    nx = game_files(arc, [romfs], prefix, cutscene_archive(locale), locale)
    ps = game_files(arc, ps4, prefix, cutscene_archive(locale), locale)
    if not ps:
        print('cutscenes: the PS4 folder has none for %s' % locale)
        return
    what = 'picture and sound' if video and sound else 'picture' if video else 'sound'
    done = same = skipped = 0
    with tempfile.TemporaryDirectory() as tmp:
        for k in sorted(ps):
            if k not in nx:
                continue
            name = nx[k][1]
            rel = name.replace('\\', '/')
            pd = arc.read(*ps[k])
            nd = arc.read(*nx[k])
            pk = [s[1] for s in ogg_streams(pd) if s[1] != 'other']
            nk = [s[1] for s in ogg_streams(nd) if s[1] != 'other']
            # The game picks a film's sound track by its place among the Vorbis streams
            # (one per class and sex in the interstitials). The PS4's line up with the
            # Switch's, which adds two at the end of three films (Act II to IV's first;
            # no hero hears those, as the Crusader and Necromancer have their own films):
            # those are kept from the Switch's.
            pv, nv = pk.count('vorbis'), nk.count('vorbis')
            if pk.count('theora') != 1 or nk.count('theora') != 1 or pv == 0 or pv > nv:
                log.write('%s left out: streams %s / %s\n' % (name, pk, nk))
                skipped += 1
                continue
            (pw, ph), (nw, nh) = picture_size(pd), picture_size(nd)
            (pc, pb), (nc, nb) = sound_format(pd), sound_format(nd)
            better_picture, worse_picture = pw * ph > nw * nh, pw * ph < nw * nh
            better_sound, worse_sound = (pc, pb) > (nc, nb), (pc, pb) < (nc, nb)
            note = '%dx%d %d ch %d kbit/s -> %dx%d %d ch %d kbit/s' % (nw, nh, nc, nb // 1000, pw, ph, pc, pb // 1000)
            if not ((video and better_picture) or (sound and better_sound)):
                log.write('%s not better for %s (%s)\n' % (name, what, note))
                same += 1
                continue
            # Each part is the PS4's when it was asked for and is better, or when it is the
            # same on both; otherwise it stays the Switch's.
            ps4_picture = (video and better_picture) or not (better_picture or worse_picture)
            ps4_sound = (sound and better_sound) or not (better_sound or worse_sound)
            if ps4_picture and ps4_sound and pv == nv:
                data = pd
            else:
                if not shutil.which('ffmpeg'):
                    sys.exit('%s: mixing the two versions\' films needs ffmpeg' % name)
                a, b, c = (os.path.join(tmp, x) for x in ('ps4.ogv', 'nx.ogv', 'out.ogv'))
                open(a, 'wb').write(pd)
                open(b, 'wb').write(nd)
                tracks = [(a if ps4_sound else b, i) for i in range(pv)] + [(b, i) for i in range(pv, nv)]
                remux(a if ps4_picture else b, tracks, c)
                data = open(c, 'rb').read()
                kept = [x for x, y in (('picture', ps4_picture), ('sound', ps4_sound)) if not y]
                if nv > pv:
                    kept.append('last %d tracks' % (nv - pv))
                note += ' (the Switch\'s %s)' % ', '.join(kept)
            log.write('%s %s\n' % (name, note))
            if write(rel, data):
                done += 1
    print('cutscenes (%s, %s): %d written, %d no better, %d left out; %d of the Switch\'s have no PS4 copy' % (
        locale, what, done, same, skipped, len(set(nx) - set(ps))))


# --- output -----------------------------------------------------------------------------

def read_manifest(out):
    """{file: the part of the pack that wrote it (textures, data ...; None if the manifest is
    older than parts)} of what the pack wrote to `out`."""
    path = os.path.join(out, MANIFEST)
    if not os.path.exists(path):
        return {}
    files = {}
    for line in open(path):
        line = line.rstrip('\n')
        if line.strip() and not line.startswith('#'):
            part, tab, rel = line.partition('\t')
            files[rel if tab else part] = part if tab else None
    return files


def read_no_switch(out):
    """The parts in `out` that an earlier run wrote with --no-switch."""
    path = os.path.join(out, MANIFEST)
    if not os.path.exists(path):
        return set()
    return {line.rstrip('\n').split('\t', 1)[1] for line in open(path) if line.startswith(NO_SWITCH_PART + '\t')}


def delete(out, files, archive=None):
    """Deletes those of the pack's files that are there (in the folder, or in `archive`, an
    open make_pack_archive.ArchiveWriter), then the folders they leave empty."""
    gone = 0
    for rel in files:
        path = os.path.join(out, rel)
        if os.path.isfile(path):
            os.remove(path)
            gone += 1
        elif archive is not None and archive.has(rel):
            archive.remove(rel)
            gone += 1
    for rel in sorted({os.path.dirname(r) for r in files}, key=len, reverse=True):
        while rel and os.path.isdir(os.path.join(out, rel)) and not os.listdir(os.path.join(out, rel)):
            os.rmdir(os.path.join(out, rel))
            rel = os.path.dirname(rel)
    return gone


def remove(out):
    gone = delete(out, read_manifest(out))
    gone += len(packfile.read_index(os.path.join(out, packfile.NAME)) or {})
    # The archive holds only the pack's files (others in the folder stay files).
    for extra in (MANIFEST, 'ps4pack_log.txt', packfile.NAME):
        if os.path.exists(os.path.join(out, extra)):
            os.remove(os.path.join(out, extra))
    print('removed %d files the pack wrote from %s' % (gone, out))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--ps4', action='append', default=[],
                    help='your PS4 copy: its game folder holding CPKs/, or a folder holding the base game\'s and '
                         'the update\'s side by side; give it twice (base game first) for two folders elsewhere')
    ap.add_argument('--game', default=os.path.join(REPO, 'game', '2.7.7'), help='your 2.7.7 dump (default game/2.7.7)')
    ap.add_argument('--out', default=os.path.join(REPO, 'save', '2.7.7', 'loose'),
                    help='the Loose Files folder (default save/2.7.7/loose; D3_SNO_DIR if you set one)')
    ap.add_argument('--textures', action='store_true', help='the larger textures')
    ap.add_argument('--video', action='store_true', help='the cutscenes\' 1080p picture')
    ap.add_argument('--sound', action='store_true', help='the cutscenes\' 5.1 sound')
    ap.add_argument('--all-textures', action='store_true',
                    help='every texture, each from the PS4\'s own file, in place of --textures (PS4-only route)')
    ap.add_argument('--index', action='store_true',
                    help='index.txt, naming the pack\'s files the game\'s list leaves out (the Xbox One button '
                         'pictures); written with --all-textures too (PS4-only route)')
    ap.add_argument('--fonts', action='store_true', help='the fonts\' 1080- and 2160-line glyph sets')
    ap.add_argument('--data', action='store_true', help='the data files that differ only in their header (PS4-only route)')
    ap.add_argument('--materials', action='store_true', help='the materials, with the textures the game lacks taken out (PS4-only route)')
    ap.add_argument('--strings', action='store_true', help='labels the game asks for that the PS4\'s string lists keep under others (PS4-only route)')
    ap.add_argument('--ui', action='store_true', help='the UI layouts, with the Switch\'s version (PS4-only route)')
    ap.add_argument('--particles', action='store_true', help='the particle systems, in the Switch\'s layout (PS4-only route)')
    ap.add_argument('--models', action='store_true', help='the models, in the Switch\'s layout (PS4-only route)')
    ap.add_argument('--soundbanks', action='store_true', help='the sound effects, decoded from ATRAC9 to PCM with ffmpeg (PS4-only route)')
    ap.add_argument('--shaders', metavar='PROGRAMS',
                    help='the shader files with the PS4\'s programs, which go to PROGRAMS for tools/ps4shader to '
                         'translate (PS4-only route)')
    ap.add_argument('--authored', action='store_true',
                    help='with --shaders: hand-written FXAA and gamma pixel shaders, for a game folder with no '
                         'Switch files (tools/ps4/ps4game.py)')
    ap.add_argument('--types', default=os.path.join(REPO, 'build', 'port10', 'types277.json'),
                    help='the 2.7.7 type tables for --particles and --models (default build/port10/types277.json)')
    ap.add_argument('--locale', default='enUS', help='the language of the cutscenes and the voices in --soundbanks (enUS, esMX or frFR; default enUS)')
    ap.add_argument('--no-switch', action='store_true',
                    help='read nothing of the Switch\'s (no --game): the PS4\'s headers are kept, which the Loose Files '
                         'mod fixes as the game reads them; implies --authored; not with --textures, --data, --video or --sound')
    ap.add_argument('--archive', action='store_true',
                    help='write the files into one archive, OUT/data.d3pack, instead of one file each (quicker '
                         'first starts, above all on Windows; nothing is written twice)')
    ap.add_argument('--remove', action='store_true', help='delete what the pack wrote to --out, and stop')
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    if a.remove:
        remove(out)
        return
    if not (a.textures or a.all_textures or a.index or a.video or a.sound or a.fonts or a.strings or a.data or a.ui or a.materials or a.particles or a.models or a.soundbanks or a.shaders):
        ap.error('choose at least one of --textures, --all-textures, --index, --video, --sound, --fonts, --strings, --data, --ui, --materials, --particles, '
                 '--models, --soundbanks, --shaders')
    if (a.particles or a.models) and not os.path.exists(a.types):
        ap.error('--particles and --models need the 2.7.7 type tables, %s: run a build with D3_MOD_LOOSE_FILES=1 and '
                 'D3_DUMP_TYPES=%s' % (a.types, a.types))
    ps4 = game_folders(a.ps4)
    if not ps4:
        ap.error('--ps4 must name a folder holding CPKs/, or one holding such folders (base game and update)')
    print('PS4 folders: %s' % ', '.join(ps4))
    global NO_SWITCH
    NO_SWITCH = a.no_switch
    if NO_SWITCH:
        if a.textures or a.data or a.video or a.sound:
            ap.error('--textures, --data, --video and --sound compare with the Switch\'s files: not with --no-switch')
        a.authored = True
        romfs = None
    else:
        romfs = os.path.join(a.game, 'romfs')
        if not os.path.isdir(os.path.join(romfs, 'CPKs')):
            ap.error('%s has no romfs/CPKs' % a.game)
    os.makedirs(out, exist_ok=True)
    mine = read_manifest(out)
    clean = read_no_switch(out)  # parts an earlier run wrote with --no-switch
    written = {}                # file -> part
    kept = []
    part = ['']                 # the part being written
    # --archive: an archive a stopped run left is added to (its index is the last one saved).
    archive = packfile.ArchiveWriter(os.path.join(out, packfile.NAME)) if a.archive else None

    def write(rel, data):
        path = os.path.join(out, rel)
        if os.path.exists(path) and rel not in mine:
            kept.append(rel)
            return False
        if archive is not None and not packfile.stays_loose(rel):
            archive.add(rel, data)
            if os.path.exists(path):        # an earlier run's file, now in the archive
                os.remove(path)
            if archive.since_commit >= packfile.CHECKPOINT:
                archive.commit()
        else:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path + '.part', 'wb') as f:
                f.write(data)
            os.replace(path + '.part', path)
        written[rel] = part[0]
        return True

    def has(rel):
        """Whether the pack has the file: in the folder, or in the archive."""
        return os.path.exists(os.path.join(out, rel)) or (archive is not None and archive.has(rel))

    write.has = has

    def save_manifest(files, clean):
        parts = set(files.values())
        with open(os.path.join(out, MANIFEST), 'w') as f:
            f.write('# Written by tools/ps4/ps4pack.py (part, tab, file); --remove deletes these.\n')
            if files and None not in parts and parts <= clean:
                f.write(NO_SWITCH_PACK + '\n')
            f.writelines('%s\t%s\n' % (NO_SWITCH_PART, p) for p in sorted(clean & parts))
            f.writelines('%s\t%s\n' % (p, rel) if p else rel + '\n' for rel, p in sorted(files.items()))

    t0 = time.time()
    arc = Archives()
    try:
        build_parts(a, arc, ps4, romfs, out, write, part)
    except BaseException:
        # A run that stops part-way still records what it wrote, so the next run may replace
        # those files (otherwise they would be "not the pack's" and kept as they are). Nothing
        # is deleted, and the parts it was writing are not marked complete (no #no-switch-part).
        files = dict(mine)
        files.update(written)
        if archive is not None:
            archive.close()
        save_manifest(files, clean - set(written.values()))
        raise
    # Files an earlier run of a part run again wrote and this one did not (left out this time);
    # the other parts' files stay.
    ran = set(written.values()) | {p for p, on in (
        ('textures', a.textures or a.all_textures), ('index', NO_SWITCH and (a.all_textures or a.index)), ('fonts', a.fonts), ('strings', a.strings), ('data', a.data), ('ui', a.ui), ('materials', a.materials),
        ('particles', a.particles), ('models', a.models), ('shaders', a.shaders), ('soundbanks', a.soundbanks),
        ('cutscenes', a.video or a.sound)) if on}
    delete(out, sorted(rel for rel, p in mine.items() if rel not in written and p in ran), archive)
    if archive is not None:
        archive.close()
        packfile.remove_empty_folders(out)     # an earlier run's, now that its files are in the archive
        reopened = packfile.ArchiveWriter(archive.path)
        packfile.compact_if_wasteful(reopened)
        reopened.f.close()
    files = {rel: p for rel, p in mine.items() if p not in ran and rel not in written}
    files.update(written)
    clean = (clean - ran) | (ran if NO_SWITCH else set())
    save_manifest(files, clean)
    if kept:
        print('%d files already in %s were not the pack\'s and were left alone (first: %s)' % (len(kept), out, kept[0]))
    print('done in %.0f s: %d files in %s' % (time.time() - t0, len(written), out))


def build_parts(a, arc, ps4, romfs, out, write, part):
    """The parts asked for, in order; `part` names the one being written."""
    with open(os.path.join(out, 'ps4pack_log.txt'), 'w') as log:
        if a.all_textures:
            part[0] = 'textures'
            build_all_textures(arc, ps4, romfs, out, write, log, a.locale)
        elif a.textures:
            part[0] = 'textures'
            build_textures(arc, ps4, romfs, out, write, log)
        if NO_SWITCH and (a.all_textures or a.index):
            part[0] = 'index'
            build_index(arc, ps4, romfs, out, write, log)
        if a.fonts:
            part[0] = 'fonts'
            build_fonts(arc, ps4, romfs, out, write, log)
        if a.strings:
            part[0] = 'strings'
            build_strings(arc, ps4, romfs, out, write, log)
        if a.data:
            part[0] = 'data'
            build_data(arc, ps4, romfs, out, write, log)
        if a.ui:
            part[0] = 'ui'
            build_ui(arc, ps4, romfs, out, write, log)
        if a.materials:
            part[0] = 'materials'
            build_materials(arc, ps4, romfs, out, write, log)
        if a.particles or a.models:
            types = load_types(a.types)
        if a.particles:
            part[0] = 'particles'
            build_particles(arc, ps4, romfs, out, write, log, types)
        if a.models:
            part[0] = 'models'
            build_models(arc, ps4, romfs, out, write, log, types)
        if a.shaders:
            part[0] = 'shaders'
            build_shaders(arc, ps4, romfs, out, write, log, os.path.abspath(a.shaders), a.authored)
        if a.soundbanks:
            part[0] = 'soundbanks'
            build_soundbanks(arc, ps4, romfs, out, write, log, shutil.which('ffmpeg') or 'ffmpeg', a.locale)
        if a.video or a.sound:
            part[0] = 'cutscenes'
            build_cutscenes(arc, ps4, romfs, out, write, log, a.locale, a.video, a.sound)


if __name__ == '__main__':
    main()
