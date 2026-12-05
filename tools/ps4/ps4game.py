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

With --list it makes that list and no links. --refresh rechecks the player's selected copy
before replacing the list at Play.
RecompLauncher's setup and Play use it (tools/release.py, tools/release/launcher.c and
NSD3Recomp.sh): Play writes the list again from the copy the launcher passes, so a copy the
player moved and picked again is read from its new place, and moving the game copies no
archives (hard links would be copied in full).
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ps4pack import game_folders  # noqa: E402


def choose(sources):
    """{name: path} of every .cpk of the folders in `sources`, a later folder's copy winning."""
    chosen = {}
    for folder in sources:
        if os.path.isdir(folder):
            for name in sorted(os.listdir(folder)):
                if name.lower().endswith('.cpk'):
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


def list_in_place(folders, out, romfs):
    """No links allowed: list each archive and where it goes in OUT/ps4game-files.txt, which the
    game follows (it opens the archive where it is), and make the folders it lists them in."""
    places = [(os.path.join('romfs', 'CPKs'), choose([os.path.join(f, 'CPKs') for f in folders])),
              (os.path.join('romfs', 'Update', 'CPKs'), choose([os.path.join(f, 'Update', 'CPKs') for f in folders]))]
    for place, _ in places:
        os.makedirs(os.path.join(out, place), exist_ok=True)
    with open(os.path.join(out, LISTED), 'w') as f:
        f.write('# Each line: where the archive goes (under %s), a tab, the archive. The game reads\n'
                '# each archive from where it is (src/nn/fs/fs.cpp).\n' % out)
        for place, chosen in places:
            for name, src in sorted(chosen.items()):
                f.write('%s\t%s\n' % (os.path.join(place, name).replace(os.sep, '/'), src))
    return sum(len(c) for _, c in places)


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
    if a.list or a.refresh:
        n = list_in_place(folders, out, romfs)
        print('%s: the game reads the %d archives from where they are (%s)' % (out, n, os.path.join(out, LISTED)))
        return
    hard = not can_link(out)
    try:
        cpks = link_folder([os.path.join(f, 'CPKs') for f in folders], os.path.join(romfs, 'CPKs'), hard)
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


if __name__ == '__main__':
    main()
