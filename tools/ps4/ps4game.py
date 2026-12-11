#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""ps4game.py: a game folder (for D3_GAME_DIR) holding the PS4 release's archives, so the game
runs from the PS4's data with no Switch romfs.

    python3 tools/ps4/ps4game.py --ps4 /path/to/PS4 --out /path/to/ps4game

OUT/romfs/CPKs holds the base game's archives, each replaced by the update's copy where it has
one, and OUT/romfs/Update/CPKs the update's patches, which the game applies in order
(SNOFilesApplyAllHotfixInFolder). They are symbolic links: nothing is copied. Nothing is
decrypted or unpacked; only the archives (CPKs) are used, never the PS4's executable.

The PS4's files that differ from what the game reads (textures, models, shaders and the rest)
come from the PS4 pack (tools/ps4/ps4pack.py) in the Loose Files folder (D3_SNO_DIR), which the
game reads before the archives; the rest have only an older header version, which the Loose
Files mod rewrites as the game reads it (D3_MOD_LOOSE_FILES).

Windows lets only an administrator, or anyone with Developer Mode on, make symbolic links.
Without that, the archives are hard links instead (still nothing copied), which any user may
make but only on the drive the archives are on; OUT/romfs/.../.ps4game-made lists them, so a
later run replaces only its own. If that fails too (the archives are on another drive), each
archive and where it goes is listed in OUT/ps4game-files.txt, and the game reads the archives
from where they are (src/nn/fs/fs.cpp follows that list).

With --list it makes that list and no links, and removes the links an older run made there.
--refresh rechecks the player's selected copy before replacing the list at Play.
The release's setup always lists (tools/release.py; issue #132: Windows Explorer counted a
hard-linked archive twice, once in the copy and once in the game folder, and a player could
not tell that the copy was still needed). Under RecompLauncher, Play writes the list again from
the copy the launcher passes (tools/release/launcher.c and NSD3Recomp.sh), so a copy the player
moved and picked again is read from its new place; without it, Play checks the list and opens
the setup when the copy has moved. Links are left for developers' own builds (tools/mods.py).
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ps4pack import game_folders  # noqa: E402
import zar  # noqa: E402


# A language's own archives (jpJP_Common.cpk, ztCN_Act1.cpk ...), and the one the game looks for
# to know the language is there (Game.cpp LocaleIsInstalled).
LANGUAGE_CPK = re.compile(r'^[a-z]{2}[A-Z]{2}_.+\.cpk$', re.IGNORECASE)
LANGUAGE_COMMON = re.compile(r'^[a-z]{2}[A-Z]{2}_Common\.cpk$', re.IGNORECASE)
LANGUAGE_PACKS = 'language-packs'   # in the Switch copy's folder: the language packs' RomFS


def language_pack_folders(folder):
    """The folders holding a Switch language pack's archives for the copy whose romfs is `folder`
    (issue 122). On the Switch, Japanese, Chinese, Korean and the rest are add-on content that
    the console mounts beside the game; the pack's RomFS holds jpJP_Common.cpk and the rest at
    its top. They are found anywhere in the copy's folder (a language-packs folder, or a pack
    extracted over the game's romfs) apart from the game's own CPKs. A PS4 copy has none."""
    if os.path.basename(os.path.normpath(folder)).lower() != 'romfs' or zar.split(folder):
        return []
    root = os.path.dirname(os.path.normpath(folder))
    own = {os.path.normcase(os.path.normpath(os.path.join(folder, *p))) for p in (('CPKs',), ('Update', 'CPKs'))}
    found = []
    for here, dirs, names in os.walk(root):
        if os.path.normcase(os.path.normpath(here)) in own:
            dirs[:] = []
            continue
        dirs.sort()
        if any(LANGUAGE_COMMON.match(n) for n in names):
            found.append(here)
    return found


def cpk_sources(folders):
    """The folders whose .cpk files go in romfs/CPKs: the language packs' first, so that the
    game's own copy of an archive wins, then each game folder's CPKs."""
    packs = [p for f in folders for p in language_pack_folders(f)]
    return [(p, LANGUAGE_CPK) for p in packs] + [os.path.join(f, 'CPKs') for f in folders]


def choose(sources):
    """{name: path} of every .cpk of the folders in `sources`, a later folder's copy winning. A
    source may be (folder, pattern) to take only the names the pattern matches."""
    chosen = {}
    for source in sources:
        folder, pattern = source if isinstance(source, tuple) else (source, None)
        if zar.isdir(folder):
            for name in sorted(zar.listdir(folder)):
                if name.lower().endswith('.cpk') and (pattern is None or pattern.match(name)):
                    chosen[name] = os.path.join(folder, name)
    return chosen


def can_link(folder):
    """Whether this user may make a symbolic link in `folder` (on Windows, only an
    administrator or with Developer Mode on)."""
    os.makedirs(folder, exist_ok=True)
    probe = os.path.join(folder, '.ps4game-link-test')
    try:
        os.symlink(os.path.abspath(__file__), probe)
    except (OSError, NotImplementedError):
        return False
    os.remove(probe)
    return True


MADE = '.ps4game-made'  # in each folder: the names of the hard links this script made there


def link_folder(sources, dst, hard=False):
    """Link every .cpk of the folders in `sources` into dst, a later folder's copy winning:
    symbolic links, or hard links when `hard` (which need the archives on the same drive as
    dst, and raise OSError if they are not). Returns the names linked."""
    os.makedirs(dst, exist_ok=True)
    chosen = choose(sources)
    record = os.path.join(dst, MADE)
    made = set()
    if os.path.exists(record):
        with open(record) as f:
            made = {line.strip() for line in f if line.strip()}
    for name in sorted(os.listdir(dst)):
        path = os.path.join(dst, name)
        if (os.path.islink(path) or name in made) and name not in chosen:
            os.remove(path)
    linked = set()
    try:
        for name, src in chosen.items():
            path = os.path.join(dst, name)
            if os.path.islink(path):
                if not hard and os.readlink(path) == src:
                    continue
                os.remove(path)
            elif os.path.exists(path):
                if hard and os.path.samefile(path, src):
                    linked.add(name)
                    continue
                if name not in made:
                    sys.exit('%s exists and is not a link this script made; not touching it' % path)
                os.remove(path)
            if hard:
                os.link(src, path)
                linked.add(name)
            else:
                os.symlink(src, path)
    finally:
        with open(record, 'w') as f:
            f.write(''.join(n + '\n' for n in sorted(linked)))
    return sorted(chosen)


LISTED = 'ps4game-files.txt'


def drop_links(dst, chosen):
    """Remove the links an older setup made in dst (symbolic links, and the hard links its
    .ps4game-made names), now that the archives are listed instead (issue #132: Explorer counts a
    hard-linked archive once in the PS4 copy and again in the game folder). A hard link is
    removed only while another name keeps its data: the player's copy has the archive (it is
    listed), or the file has another link. One that is the last copy of its data is kept and
    said. Returns the names removed."""
    record = os.path.join(dst, MADE)
    if not os.path.isdir(dst):
        return []
    made = set()
    if os.path.exists(record):
        with open(record) as f:
            made = {line.strip() for line in f if line.strip()}
    dropped, kept = [], []
    for name in sorted(os.listdir(dst)):
        path = os.path.join(dst, name)
        if os.path.islink(path):
            os.remove(path)
            dropped.append(name)
        elif name in made and os.path.isfile(path):
            src = chosen.get(name)
            other = os.stat(path).st_nlink > 1
            if other or (src and os.path.exists(src)):
                os.remove(path)
                dropped.append(name)
            else:
                kept.append(name)
    if kept:
        print('%s: kept %d archive(s) that are the only copy left of their data (%s); delete them yourself '
              'if your copy has them again' % (dst, len(kept), ', '.join(kept)))
        with open(record, 'w') as f:
            f.write(''.join(n + '\n' for n in kept))
    elif os.path.exists(record):
        os.remove(record)
    return dropped


def list_in_place(folders, out, romfs):
    """List each archive and where it goes in OUT/ps4game-files.txt, which the game follows (it
    opens the archive where it is), and make the folders it lists them in. Links an older setup
    made there are removed (drop_links)."""
    places = [(os.path.join('romfs', 'CPKs'), choose(cpk_sources(folders))),
              (os.path.join('romfs', 'Update', 'CPKs'), choose([os.path.join(f, 'Update', 'CPKs') for f in folders]))]
    dropped = 0
    for place, chosen in places:
        dropped += len(drop_links(os.path.join(out, place), chosen))
        os.makedirs(os.path.join(out, place), exist_ok=True)
    if dropped:
        print('%s: removed %d links an older setup made (nothing of your copy is deleted)' % (out, dropped))
    with open(os.path.join(out, LISTED), 'w') as f:
        f.write('# Each line: where the archive goes (under %s), a tab, the archive. The game reads\n'
                '# each archive from where it is (src/nn/fs/fs.cpp).\n' % out)
        for place, chosen in places:
            for name, src in sorted(chosen.items()):
                f.write('%s\t%s\n' % (os.path.join(place, name).replace(os.sep, '/'), src))
    return sum(len(c) for _, c in places)


# The archives the game opens first (SNOFiles.cpp sOpenSNOPacks): without any of them it stops
# at once with "Game check failed: line 7982" (issue 290), so Play checks them first.
FIRST_ARCHIVES = ('Common.cpk', 'CoreCommon.cpk', 'ClientCommon.cpk', 'ServerCommon.cpk')


def listed_problems(out):
    """What in OUT/ps4game-files.txt the game could not open: archives it lists that are not
    where it says (a copy moved, or a .nup's unpacked folder deleted), and the first archives
    the game opens that it does not list (a folder picked that is not the whole copy). One line
    each, the first few; none when the list is fine or there is no list."""
    path = os.path.join(out, LISTED)
    if not os.path.isfile(path):
        return []
    missing, have = [], set()
    with open(path, encoding='utf-8') as f:
        for line in f:
            if line.startswith('#') or '\t' not in line:
                continue
            place, src = line.rstrip('\r\n').split('\t', 1)
            if os.path.dirname(place).lower() == 'romfs/cpks':
                have.add(os.path.basename(place).lower())
            # An archive inside a .zar is looked for as the .zar itself.
            found = re.search(r'\.zar(?=[/\\])', src, re.IGNORECASE)
            if not os.path.exists(src[:found.end()] if found else src):
                missing.append(src)
    problems = ['%s is missing' % src for src in missing[:3]]
    if len(missing) > 3:
        problems.append('and %d more of its archives are missing' % (len(missing) - 3))
    absent = [name for name in FIRST_ARCHIVES if name.lower() not in have]
    if absent:
        problems.append('your copy has no %s (its CPKs folder)' % ', '.join(absent))
    return problems


def check_listed(out, copy):
    """Stops Play (exit code 1, which the launcher reports) with what is wrong when the game
    could not open its archives from the list, instead of the game stopping with no word."""
    problems = listed_problems(out)
    if not problems:
        return
    print('%s: the game could not open its archives from %s:' % (out, copy))
    for problem in problems:
        print('  ' + problem)
    print('Put your copy back where it was set up from, or pick where it is now and run the setup again '
          '(in RecompLauncher, the game\'s setup or repair; otherwise NSD3Recomp --setup).')
    raise SystemExit(1)


def refresh_folders(game, update):
    # Setup already checks its resolved folders. Play gets the player's original selections,
    # which may have changed on disk since setup.
    from release import Stop, copy_folders, switch_copy
    try:
        switch = switch_copy(game, update)
        if switch:
            return [os.path.join(switch, 'romfs')]
        return copy_folders(game, update)
    except Stop:
        raise SystemExit(1) from None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--ps4', action='append', default=[], required=True,
                    help='your PS4 copy (as for ps4pack.py): the base game and the update')
    ap.add_argument('--out', required=True, help='the game folder to make (set D3_GAME_DIR to it)')
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument('--list', action='store_true', help='list the resolved archives without making links')
    mode.add_argument('--refresh', action='store_true', help='check the selected copy and refresh the list for Play')
    a = ap.parse_args()
    # A .nup (the Switch copy kept in one file) is unpacked by the setup (tools/release.py) into
    # the data folder, and the game folder was made from there: nothing of it to list again.
    nups = [p for p in a.ps4 if p.lower().endswith('.nup') and os.path.isfile(p)]
    if nups and len(nups) == len(a.ps4):
        print('%s: the game reads the archives the setup unpacked from %s' % (a.out, nups[0]))
        if a.refresh:
            check_listed(os.path.abspath(a.out), nups[0])
        return
    if a.refresh:
        if len(a.ps4) > 2:
            ap.error('--refresh takes a game folder and at most one update folder')
        folders = refresh_folders(a.ps4[0], a.ps4[1] if len(a.ps4) == 2 else None)
    else:
        folders = game_folders(a.ps4)
    if not folders:
        ap.error('--ps4 must name a folder holding CPKs/, or one holding such folders (base game and update)')
    out = os.path.abspath(a.out)
    romfs = os.path.join(out, 'romfs')
    # A copy kept as a .zar (as shadPS4 can run it) can't be linked: its archives are inside it,
    # so they are listed, and the game reads each from the .zar (src/host/zar.cpp).
    zipped = [f for f in folders if zar.split(f)]
    if a.list or a.refresh or zipped:
        n = list_in_place(folders, out, romfs)
        print('%s: the game reads the %d archives from where they are (%s)' % (out, n, os.path.join(out, LISTED)))
        if a.refresh:
            check_listed(out, ', '.join(folders))
        return
    hard = not can_link(out)
    try:
        cpks = link_folder(cpk_sources(folders), os.path.join(romfs, 'CPKs'), hard)
        patches = link_folder([os.path.join(f, 'Update', 'CPKs') for f in folders],
                              os.path.join(romfs, 'Update', 'CPKs'), hard)
    except OSError as e:
        n = list_in_place(folders, out, romfs)
        print('%s: no links allowed here (%s); the game reads the %d archives from where they are (%s)'
              % (out, e.strerror or e, n, os.path.join(out, LISTED)))
        return
    if os.path.exists(os.path.join(out, LISTED)):
        os.remove(os.path.join(out, LISTED))
    print('%s: %d archives, %d patches, %s links (from %s)'
          % (romfs, len(cpks), len(patches), 'hard' if hard else 'symbolic', ', '.join(folders)))
    packs = [p for f in folders for p in language_pack_folders(f)]
    if packs:
        print('%s: language packs from %s' % (romfs, ', '.join(packs)))


if __name__ == '__main__':
    main()
