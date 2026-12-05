# SPDX-License-Identifier: GPL-3.0-or-later
"""How the setup step finds the player's PS4 folders (tools/release.py copy_folders,
tools/ps4/ps4pack.py game_folders and read_sfo) and a Switch copy's folder (switch_copy), on
small made-up folders: no game data."""
import contextlib
import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "ps4"))
import release  # noqa: E402
from ps4game import list_in_place  # noqa: E402
from ps4pack import game_folders, read_sfo  # noqa: E402


def archive_header():
    # These tests use the fixed CPK header without carrying a real file table or payload.
    return struct.pack('<IIqIiiiiiiiiiIii', 0xA1B2C3D4, 7, 64, 8, 1, 1, 128, 1, 1, 1, 1, 1, 1, 0, 65536, 16384)


def sfo(values):
    """A param.sfo holding values (str as UTF-8 text, int as a 32-bit integer)."""
    keys, data, entries = b"", b"", []
    for k, v in values.items():
        raw = struct.pack("<I", v) if isinstance(v, int) else v.encode() + b"\0"
        size = (len(raw) + 3) & ~3
        entries.append(struct.pack("<HHIII", len(keys), 0x0404 if isinstance(v, int) else 0x0204,
                                   len(raw), size, len(data)))
        keys += k.encode() + b"\0"
        data += raw.ljust(size, b"\0")
    keys = keys.ljust((len(keys) + 3) & ~3, b"\0")
    key_start = 20 + 16 * len(entries)
    return (struct.pack("<4sIIII", b"\0PSF", 0x101, key_start, key_start + len(keys), len(entries))
            + b"".join(entries) + keys + data)


class PS4FoldersTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def folder(self, name, category=None, version="01.00", title="CUSA00242", update=False, last_patch=True,
               langs=("enUS",)):
        d = self.root / name
        (d / "CPKs").mkdir(parents=True)
        for lang in langs:
            (d / "CPKs" / f"{lang}_Common.cpk").touch()
        if update:
            (d / "Update" / "CPKs").mkdir(parents=True)
            patch = "Patch2_7_7.cpk" if last_patch else "Patch2_7_6.cpk"
            (d / "Update" / "CPKs" / patch).write_bytes(archive_header())
        if category:
            (d / "sce_sys").mkdir()
            (d / "sce_sys" / "param.sfo").write_bytes(
                sfo({"APP_VER": version, "CATEGORY": category, "TITLE_ID": title, "ATTRIBUTE": 0}))
        return str(d)

    def run_copy(self, game, update=None):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            try:
                return release.copy_folders(game, update), out.getvalue()
            except release.Stop:
                return None, out.getvalue()

    def base_archives(self, folder):
        for name in ("Common", "CoreCommon", "Act1", "Act2", "Act3", "Act4", "Act5"):
            (Path(folder) / "CPKs" / f"{name}.cpk").write_bytes(archive_header())

    def test_read_sfo(self):
        game = self.folder("CUSA00242", "gd")
        self.assertEqual(read_sfo(game), {"APP_VER": "01.00", "CATEGORY": "gd", "TITLE_ID": "CUSA00242",
                                          "ATTRIBUTE": 0})
        self.assertIsNone(read_sfo(self.folder("bare")))
        (self.root / "bare" / "sce_sys").mkdir()
        (self.root / "bare" / "sce_sys" / "param.sfo").write_bytes(b"\0PSF\1")
        self.assertIsNone(read_sfo(str(self.root / "bare")))

    def test_separate_update(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("elsewhere", "gp", "01.47", update=True)
        found, out = self.run_copy(game, upd)
        self.assertEqual(found, [game, upd], out)

    def test_patch_beside_game(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00242-patch", "gp", "01.47", update=True)
        self.assertEqual(game_folders([game]), [game, upd])
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)

    def test_update_beside_game_any_case(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00242-UPDATE", "gp", "01.47", update=True)
        self.assertEqual(self.run_copy(game)[0], [game, upd])

    def test_merged_dump(self):
        game = self.folder("CUSA00242", "gd", "01.00", update=True)
        self.assertEqual(self.run_copy(game)[0], [game])

    def test_merged_dump_with_patch_metadata(self):
        game = self.folder("CUSA00242", "gp", "01.47", update=True)
        self.base_archives(game)
        found, out = self.run_copy(game)
        self.assertEqual(found, [game], out)

    def test_european_merged_dump_with_patch_metadata(self):
        game = self.folder("CUSA00433", "gp", "01.52", title="CUSA00433", update=True)
        self.base_archives(game)
        self.assertEqual(self.run_copy(game)[0], [game])

    def test_merged_dump_with_older_patch(self):
        game = self.folder("CUSA00242", "gp", "01.46", update=True, last_patch=False)
        self.base_archives(game)
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)

    def test_parent_with_older_patch_beside_current_merged_dump(self):
        patch = self.folder("a-patch", "gp", "01.46", update=True, last_patch=False)
        (Path(patch) / "CPKs" / "CoreCommon.cpk").write_bytes(archive_header())
        game = self.folder("z-merged", "gp", "01.47", update=True)
        self.base_archives(game)
        self.assertEqual(game_folders([str(self.root)]), [game])
        self.assertEqual(self.run_copy(str(self.root))[0], [game])

        listing = self.root / "runtime"
        folders = game_folders([str(self.root)])
        list_in_place(folders, listing, listing / "romfs")
        lines = (listing / "ps4game-files.txt").read_text().splitlines()
        self.assertIn(f"romfs/CPKs/CoreCommon.cpk\t{Path(game) / 'CPKs' / 'CoreCommon.cpk'}", lines)

    def test_older_explicit_patch_cannot_override_current_merged_dump(self):
        game = self.folder("CUSA00242", "gp", "01.47", update=True)
        self.base_archives(game)
        patch = self.folder("older", "gp", "01.46", update=True, last_patch=False)
        found, out = self.run_copy(game, patch)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)

    def test_play_refresh_keeps_list_if_explicit_patch_becomes_stale(self):
        game = self.folder("CUSA00242", "gp", "01.47", update=True)
        self.base_archives(game)
        patch = Path(self.folder("external", "gp", "01.47", update=True))
        listing = self.root / "runtime"
        args = [sys.executable, "-B", str(HERE / "ps4" / "ps4game.py"), "--refresh",
                "--ps4", game, "--ps4", str(patch), "--out", str(listing)]
        first = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        archive_list = listing / "ps4game-files.txt"
        original = archive_list.read_bytes()

        (patch / "Update" / "CPKs" / "Patch2_7_7.cpk").unlink()
        (patch / "CPKs" / "CoreCommon.cpk").write_bytes(archive_header())
        second = subprocess.run(args, capture_output=True, text=True)
        self.assertNotEqual(second.returncode, 0)
        self.assertIn("wrong-input update", second.stdout)
        self.assertEqual(archive_list.read_bytes(), original)

    def test_truncated_base_archive_cannot_make_patch_a_game(self):
        game = self.folder("CUSA00242", "gp", "01.47", update=True)
        self.base_archives(game)
        (Path(game) / "CPKs" / "CoreCommon.cpk").write_bytes(b"\xd4\xc3\xb2\xa1")
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("wrong-input game", out)

    def test_parent_folder(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00242-patch", "gp", "01.47", update=True)
        self.assertEqual(self.run_copy(str(self.root))[0], [game, upd])

    def test_no_param_sfo(self):
        game = self.folder("CUSA00242")
        self.base_archives(game)
        upd = self.folder("CUSA00242-patch", update=True)
        self.assertEqual(self.run_copy(game)[0], [game, upd])

    def test_update_picked_as_game(self):
        upd = self.folder("CUSA00242-patch", "gp", "01.47", update=True)
        (Path(upd) / "CPKs" / "CoreCommon.cpk").touch()
        found, out = self.run_copy(upd)
        self.assertIsNone(found)
        self.assertIn("wrong-input game", out)
        self.assertIn("base game archives", out)

    def test_update_without_metadata_picked_as_game(self):
        update = self.folder("CUSA00242-patch", update=True)
        found, out = self.run_copy(update)
        self.assertIsNone(found)
        self.assertIn("wrong-input game", out)

    def test_empty_game_cannot_borrow_explicit_update(self):
        game = self.root / "empty"
        game.mkdir()
        update = self.folder("CUSA00242", "gp", "01.47", update=True)
        self.base_archives(update)
        found, out = self.run_copy(str(game), update)
        self.assertIsNone(found)
        self.assertIn("wrong-input game", out)

    def test_directory_cannot_count_as_final_patch(self):
        game = self.folder("CUSA00242", "gd", update=True, last_patch=False)
        (Path(game) / "Update" / "CPKs" / "Patch2_7_7.cpk").mkdir()
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)

    def test_empty_file_cannot_count_as_final_patch(self):
        game = self.folder("CUSA00242", "gd", update=True, last_patch=False)
        (Path(game) / "Update" / "CPKs" / "Patch2_7_7.cpk").touch()
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)

    def test_parent_folder_of_update_only(self):
        self.folder("CUSA00242-patch", "gp", "01.47", update=True)
        found, out = self.run_copy(str(self.root))
        self.assertIsNone(found)
        self.assertIn("wrong-input game", out)

    def test_game_picked_as_update(self):
        game = self.folder("CUSA00242", "gd")
        other = self.folder("copy", "gd", update=True)
        found, out = self.run_copy(game, other)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)
        self.assertIn("is a game, not its update", out)

    def test_update_older_than_277(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00242-patch", "gp", "01.46", update=True, last_patch=False)
        found, out = self.run_copy(game, upd)
        self.assertIsNone(found)
        self.assertIn("(version 01.46) needs a readable Patch2_7_7.cpk", out)

    def test_european_copy(self):
        # CUSA00433: its update's APP_VER need not be 1.47; the 2.7.7 patch archive is what counts.
        game = self.folder("CUSA00433", "gd", title="CUSA00433", langs=("deDE", "enUS", "frFR"))
        upd = self.folder("CUSA00433-patch", "gp", "01.52", "CUSA00433", update=True)
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("CUSA00433 (European), languages deDE, enUS, frFR", out)

    def test_european_update_for_american_game(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("eu-patch", "gp", "01.47", "CUSA00433", update=True)
        found, out = self.run_copy(game, upd)
        self.assertIsNone(found)
        self.assertIn("is the update for CUSA00433, but the game is CUSA00242", out)

    def test_no_english_archives(self):
        game = self.folder("CUSA00433", "gd", title="CUSA00433", langs=("deDE", "enGB"))
        self.folder("CUSA00433-patch", "gp", "01.47", "CUSA00433", update=True, langs=())
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("no English (enUS) archives", out)
        self.assertIn("Its languages: deDE, enGB.", out)

    def test_update_for_another_title(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00243-patch", "gp", "01.47", "CUSA00243", update=True)
        found, out = self.run_copy(game, upd)
        self.assertIsNone(found)
        self.assertIn("is the update for CUSA00243", out)

    def test_no_update(self):
        found, out = self.run_copy(self.folder("CUSA00242", "gd"))
        self.assertIsNone(found)
        self.assertIn("wrong-input update Your copy has no update", out)

    def test_patch_without_update_folder_ignored(self):
        game = self.folder("CUSA00242", "gd")
        self.folder("CUSA00242-patch", "gp", "01.47", langs=())  # no Update/CPKs: not the update
        self.assertIsNone(self.run_copy(game)[0])


class SwitchFolderTest(unittest.TestCase):
    """A Switch copy extracted into a folder (release.py switch_copy): exefs/main and romfs/."""

    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def test_play_refresh_uses_extracted_switch_romfs(self):
        game = Path(self.switch())
        listing = self.root / "runtime"
        args = [sys.executable, "-B", str(HERE / "ps4" / "ps4game.py"), "--refresh",
                "--ps4", str(game), "--out", str(listing)]
        result = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        lines = (listing / "ps4game-files.txt").read_text().splitlines()
        archive = game / "romfs" / "Update" / "CPKs" / "Patch2_7_7.cpk"
        self.assertIn(f"romfs/Update/CPKs/Patch2_7_7.cpk\t{archive}", lines)

    def switch(self, magic=b"NSO0", last_patch=True, langs=("enUS",), romfs=True):
        d = self.root / "Diablo III 2.7.7"
        (d / "exefs").mkdir(parents=True)
        (d / "exefs" / "main").write_bytes(magic + bytes(60))
        if romfs:
            (d / "romfs" / "CPKs").mkdir(parents=True)
            (d / "romfs" / "Update" / "CPKs").mkdir(parents=True)
            for lang in langs:
                (d / "romfs" / "CPKs" / f"{lang}_Common.cpk").touch()
            patch = "Patch2_7_7.cpk" if last_patch else "Patch2_7_6.cpk"
            (d / "romfs" / "Update" / "CPKs" / patch).write_bytes(archive_header())
        return str(d)

    def run_switch(self, game, update=None):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            try:
                return release.switch_copy(game, update), out.getvalue()
            except release.Stop:
                return False, out.getvalue()

    def test_switch_copy(self):
        game = self.switch()
        found, out = self.run_switch(game)
        self.assertEqual(found, os.path.abspath(game))
        self.assertIn("Your copy: Nintendo Switch", out)
        # Its romfs is linked like a PS4 copy's folders (tools/ps4/ps4game.py).
        self.assertEqual(game_folders([game]), [str(Path(game) / "romfs")])

    def test_ps4_copy_is_not_switch(self):
        d = self.root / "CUSA00242"
        (d / "CPKs").mkdir(parents=True)
        self.assertIsNone(self.run_switch(str(d))[0])

    def test_switch_with_update(self):
        found, out = self.run_switch(self.switch(), update=str(self.root))
        self.assertFalse(found)
        self.assertIn("wrong-input update A Switch copy has no separate update", out)

    def test_not_an_nso(self):
        found, out = self.run_switch(self.switch(magic=b"NCA3"))
        self.assertFalse(found)
        self.assertIn("is not a Switch program", out)

    def test_no_romfs(self):
        found, out = self.run_switch(self.switch(romfs=False))
        self.assertFalse(found)
        self.assertIn("No romfs/CPKs", out)

    def test_older_than_277(self):
        found, out = self.run_switch(self.switch(last_patch=False))
        self.assertFalse(found)
        self.assertIn("older than game version 2.7.7", out)

    def test_no_english(self):
        found, out = self.run_switch(self.switch(langs=("frFR",)))
        self.assertFalse(found)
        self.assertIn("no English (enUS)", out)


class NupCopyTest(unittest.TestCase):
    """A Switch copy kept as a .nup (release.py unpack_nup): unpacked into the data folder,
    then checked as an extracted folder."""

    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def nup(self, update=True, name="game.nup"):
        import nup
        import test_nup
        base = {"exefs/main": b"NSO0" + bytes(60), "romfs/CPKs/enUS_Common.cpk": b"en",
                "romfs/CPKs/Common.cpk": b"c"}
        packages = [(nup.BASE, test_nup.TITLE, 0, base)]
        if update:
            packages.append((nup.UPDATE, test_nup.TITLE | 0x800, 655360,
                             {"exefs/main": b"NSO0" + b"\x01" * 60, "romfs/CPKs/enUS_Common.cpk": b"en",
                              "romfs/CPKs/Common.cpk": b"c2", "romfs/Update/CPKs/Patch2_7_7.cpk": archive_header()}))
        path = self.root / name
        test_nup.pack(str(path), packages)
        return str(path)

    def prepare_copy(self, game, update=None):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            try:
                self.assertTrue(release.is_nup(game))
                folder = release.unpack_nup(game, self.root / "data")
                return release.switch_copy(folder, update), out.getvalue()
            except release.Stop:
                return False, out.getvalue()

    def test_nup_with_its_update(self):
        found, out = self.prepare_copy(self.nup())
        self.assertTrue(found, out)
        self.assertTrue(found.startswith(str(self.root / "data" / release.NUP_FOLDER)))
        self.assertEqual((Path(found) / "romfs" / "CPKs" / "Common.cpk").read_bytes(), b"c2")
        self.assertIn("Your .nup: base 01001B300B9BE000 v0, update 01001B300B9BE800 v655360", out)

    def test_nup_without_the_update(self):
        found, out = self.prepare_copy(self.nup(update=False))
        self.assertFalse(found)
        self.assertIn("wrong-input game", out)
        self.assertIn("older than game version 2.7.7", out)

    def test_another_nup_replaces_the_last(self):
        first, _ = self.prepare_copy(self.nup(update=False, name="old.nup"))
        folders = list((self.root / "data" / release.NUP_FOLDER).iterdir())
        found, _ = self.prepare_copy(self.nup())
        self.assertTrue(found)
        self.assertEqual(list((self.root / "data" / release.NUP_FOLDER).iterdir()), [Path(found)])
        self.assertNotEqual(folders, [Path(found)])

    def test_not_a_nup(self):
        d = self.root / "folder"
        d.mkdir()
        self.assertFalse(release.is_nup(str(d)))
        f = self.root / "game.xci"
        f.write_bytes(b"HEAD" + bytes(100))
        self.assertFalse(release.is_nup(str(f)))


if __name__ == "__main__":
    unittest.main()
