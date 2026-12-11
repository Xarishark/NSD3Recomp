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
import mods  # noqa: E402
from ps4game import can_link, language_pack_folders, link_folder, cpk_sources, list_in_place  # noqa: E402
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
               langs=("enUS",), patch=None):
        d = self.root / name
        (d / "CPKs").mkdir(parents=True)
        for lang in langs:
            (d / "CPKs" / f"{lang}_Common.cpk").touch()
        if update:
            (d / "Update" / "CPKs").mkdir(parents=True)
            # last_patch=False: an update older than any the game takes (2.7.5, update 1.45).
            patch = patch or ("Patch2_7_7.cpk" if last_patch else "Patch2_7_5.cpk")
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
        for name in ("Common", "CoreCommon", "ClientCommon", "ServerCommon", "Act1", "Act2", "Act3", "Act4", "Act5"):
            (Path(folder) / "CPKs" / f"{name}.cpk").write_bytes(archive_header())

    def switch_with_packs(self):
        """A made-up Switch copy with a Japanese pack in language-packs and a Chinese one
        extracted over the game's romfs."""
        game = self.root / "Switch"
        (game / "exefs").mkdir(parents=True)
        (game / "romfs" / "CPKs").mkdir(parents=True)
        (game / "romfs" / "Update" / "CPKs").mkdir(parents=True)
        for name in ("enUS_Common.cpk", "Common.cpk"):
            (game / "romfs" / "CPKs" / name).write_bytes(b"game")
        ja = game / "language-packs" / "Japanese"
        ja.mkdir(parents=True)
        for name in ("jpJP_Common.cpk", "jpJP_Act1.cpk", "Common.cpk", "notes.txt"):
            (ja / name).write_bytes(b"pack")
        (game / "romfs" / "zhTW_Common.cpk").write_bytes(b"pack")
        return game

    def test_switch_language_packs_found(self):
        game = self.switch_with_packs()
        self.assertEqual(sorted(language_pack_folders(str(game / "romfs"))),
                         sorted([str(game / "language-packs" / "Japanese"), str(game / "romfs")]))
        # A PS4 copy has none.
        self.assertEqual(language_pack_folders(self.folder("CUSA00242")), [])

    def test_switch_language_packs_linked(self):
        game = self.switch_with_packs()
        out = self.root / "work"
        # Hard links where this user may not make symbolic ones (Windows without Developer Mode).
        names = link_folder(cpk_sources([str(game / "romfs")]), str(out / "CPKs"), hard=not can_link(str(out)))
        self.assertEqual(sorted(names), ["Common.cpk", "enUS_Common.cpk", "jpJP_Act1.cpk", "jpJP_Common.cpk",
                                         "zhTW_Common.cpk"])
        # The game's own Common.cpk wins over a stray copy in a pack.
        self.assertEqual((out / "CPKs" / "Common.cpk").read_bytes(), b"game")
        list_in_place([str(game / "romfs")], str(out / "listed"), str(out / "listed" / "romfs"))
        listed = (out / "listed" / "ps4game-files.txt").read_text()
        self.assertIn("romfs/CPKs/jpJP_Common.cpk\t", listed)

    def test_list_drops_older_links(self):
        # Issue #132: a game an older setup hard-linked is listed instead, its links removed,
        # and the player's copy untouched.
        game = self.switch_with_packs()
        romfs = str(game / "romfs")
        out = self.root / "linked"
        link_folder(cpk_sources([romfs]), str(out / "romfs" / "CPKs"), hard=True)
        (out / "romfs" / "CPKs" / "mine.txt").write_text("player's own")
        list_in_place([romfs], str(out), str(out / "romfs"))
        left = sorted(os.listdir(out / "romfs" / "CPKs"))
        self.assertEqual(left, ["mine.txt"])
        self.assertEqual((game / "romfs" / "CPKs" / "Common.cpk").read_bytes(), b"game")
        self.assertIn("romfs/CPKs/Common.cpk\t", (out / "ps4game-files.txt").read_text())

    def test_list_keeps_last_copy(self):
        # A hard link that is the only copy left of an archive (the copy deleted since) is kept.
        game = self.switch_with_packs()
        romfs = str(game / "romfs")
        out = self.root / "linked"
        link_folder(cpk_sources([romfs]), str(out / "romfs" / "CPKs"), hard=True)
        os.remove(game / "romfs" / "CPKs" / "Common.cpk")
        with contextlib.redirect_stdout(io.StringIO()) as said:
            list_in_place([romfs], str(out), str(out / "romfs"))
        self.assertEqual(sorted(os.listdir(out / "romfs" / "CPKs")), [".ps4game-made", "Common.cpk"])
        self.assertIn("only copy", said.getvalue())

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
        game = self.folder("CUSA00242", "gp", "01.45", update=True, last_patch=False)
        self.base_archives(game)
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)

    def test_parent_with_older_patch_beside_current_merged_dump(self):
        patch = self.folder("a-patch", "gp", "01.45", update=True, last_patch=False)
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
        patch = self.folder("older", "gp", "01.45", update=True, last_patch=False)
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
        self.assertIn("is the update (version 01.47)", out)

    def test_game_and_update_swapped(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00242-patch", "gp", "01.47", update=True)
        found, out = self.run_copy(upd, game)
        self.assertIsNone(found)
        self.assertIn("is the game, not its update", out)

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
        upd = self.folder("CUSA00242-patch", "gp", "01.45", update=True, last_patch=False)
        found, out = self.run_copy(game, upd)
        self.assertIsNone(found)
        self.assertIn("(version 01.45) needs a readable Patch2_7_7.cpk", out)

    def test_update_146(self):
        # 2.7.6 (update 1.46) runs too: setup takes it and says what it lacks.
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00242-patch", "gp", "01.46", update=True, patch="Patch2_7_6.cpk")
        found, out = self.run_copy(game, upd)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("game version 2.7.6 (update 1.46)", out)
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)

    def test_merged_dump_at_276(self):
        game = self.folder("CUSA00242", "gp", "01.46", update=True, patch="Patch2_7_6.cpk")
        self.base_archives(game)
        found, out = self.run_copy(game)
        self.assertEqual(found, [game], out)
        self.assertIn("game version 2.7.6", out)

    def test_update_146_cannot_override_current_merged_dump(self):
        game = self.folder("CUSA00242", "gp", "01.47", update=True)
        self.base_archives(game)
        patch = self.folder("older", "gp", "01.46", update=True, patch="Patch2_7_6.cpk")
        found, out = self.run_copy(game, patch)
        self.assertIsNone(found)
        self.assertIn("wrong-input update", out)

    def test_update_147_says_nothing_of_276(self):
        game = self.folder("CUSA00242", "gd")
        self.folder("CUSA00242-patch", "gp", "01.47", update=True)
        found, out = self.run_copy(game)
        self.assertIsNotNone(found, out)
        self.assertNotIn("2.7.6", out)

    def test_european_copy(self):
        # CUSA00433: its update's APP_VER need not be 1.47; the 2.7.7 patch archive is what counts.
        game = self.folder("CUSA00433", "gd", title="CUSA00433", langs=("deDE", "enUS", "frFR"))
        upd = self.folder("CUSA00433-patch", "gp", "01.52", "CUSA00433", update=True)
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("CUSA00433 (European), languages deDE, enUS, frFR", out)

    def test_european_update_for_american_game(self):
        # Another known region's update is taken, saying which languages it leaves unpatched.
        game = self.folder("CUSA00242", "gd", langs=("enUS", "frFR"))
        upd = self.folder("eu-patch", "gp", "01.46", "CUSA00434", update=True, patch="Patch2_7_6.cpk",
                          langs=("plPL",))
        (Path(upd) / "Update" / "CPKs" / "frFR_Patch2_7_6.cpk").write_bytes(archive_header())
        found, out = self.run_copy(game, upd)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("Your update is CUSA00434's (European), not CUSA00242's", out)
        self.assertIn("(enUS, plPL)", out)
        self.assertIn("game version 2.7.6", out)

    def test_unknown_title_update(self):
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("other-patch", "gp", "01.47", "CUSA99999", update=True)
        found, out = self.run_copy(game, upd)
        self.assertIsNone(found)
        self.assertIn("is the update for CUSA99999, but the game is CUSA00242", out)

    def test_british_english_copy(self):
        # The European CUSA00433 has enGB archives and no enUS ones (issue 18): the game runs in enGB.
        game = self.folder("CUSA00433", "gd", title="CUSA00433", langs=("deDE", "enGB", "esES", "frFR", "itIT"))
        upd = self.folder("CUSA00433-patch", "gp", "01.52", "CUSA00433", update=True, langs=())
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("CUSA00433 (European), languages deDE, enGB, esES, frFR, itIT", out)
        sys.path.insert(0, str(Path(__file__).resolve().parent / "ps4"))
        import ps4pack
        import stage_desktop_metadata as sdm
        self.assertEqual(ps4pack.game_locale([game, upd]), "enGB")
        self.assertEqual(ps4pack.font_locales([game, upd]), ["deDE", "enGB", "esES", "frFR", "itIT"])
        self.assertEqual(sdm.game_locale([Path(game), Path(upd)]), "enGB")

    def test_drop_sound_banks(self):
        # A pack from before the game read the PS4's sound banks itself: setup deletes its
        # converted banks (and voices.txt) from the archive, and the pack stays complete.
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import make_pack_archive as packfile
        pack = Path(self.root) / "pack"
        pack.mkdir()
        writer = packfile.ArchiveWriter(str(pack / packfile.NAME))
        writer.add("Texture/1.tex", b"t" * 100)
        writer.add("SoundBank/x/0000.fsb", b"s" * 5000)
        writer.add("SoundBank/x.sbk", b"d" * 50)
        writer.close()
        (pack / "voices.txt").write_text("enUS\n")
        (pack / "ps4pack.txt").write_text(
            "# test\n#pack\tno-switch\n#no-switch-part\tsoundbanks\n#no-switch-part\ttextures\n"
            "soundbanks\tSoundBank/x/0000.fsb\nsoundbanks\tSoundBank/x.sbk\nsoundbanks\tvoices.txt\n"
            "textures\tTexture/1.tex\n")
        self.assertEqual(mods.pack_parts(pack), {"soundbanks", "textures"})
        script = Path(__file__).resolve().parent / "ps4" / "ps4pack.py"
        done = subprocess.run([sys.executable, str(script), "--out", str(pack), "--drop", "soundbanks"],
                              capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(mods.pack_parts(pack), {"textures"})
        self.assertFalse((pack / "voices.txt").exists())
        self.assertEqual(set(packfile.read_index(str(pack / packfile.NAME))), {"Texture/1.tex"})
        self.assertTrue(mods.check_pack(pack))
        # What --drop left as dead space comes out at the next setup, once the drive has room;
        # until then the player is told how much to free, and the archive is left as it is.
        size = (pack / packfile.NAME).stat().st_size
        old_at, old_usage = mods.COMPACT_AT, mods.shutil.disk_usage
        mods.COMPACT_AT = 0
        try:
            full = old_usage(str(pack))._replace(free=10)
            mods.shutil.disk_usage = lambda path: full
            with contextlib.redirect_stdout(io.StringIO()) as said:
                mods.compact_pack(pack)
            self.assertIn("set up again", said.getvalue())
            self.assertEqual((pack / packfile.NAME).stat().st_size, size)
            mods.shutil.disk_usage = old_usage
            with contextlib.redirect_stdout(io.StringIO()):
                mods.compact_pack(pack)
        finally:
            mods.COMPACT_AT, mods.shutil.disk_usage = old_at, old_usage
        self.assertLess((pack / packfile.NAME).stat().st_size, size)
        self.assertEqual(set(packfile.read_index(str(pack / packfile.NAME))), {"Texture/1.tex"})
        self.assertTrue(mods.check_pack(pack))
        # The stamp no longer names voices: a game set up with other languages' voices is set up
        # again, which deletes them.
        self.assertNotIn("voices", release.stamp(["game"]))

    def test_no_english_archives(self):
        game = self.folder("CUSA00433", "gd", title="CUSA00433", langs=("deDE", "frFR"))
        self.folder("CUSA00433-patch", "gp", "01.47", "CUSA00433", update=True, langs=())
        found, out = self.run_copy(game)
        self.assertIsNone(found)
        self.assertIn("no English, Brazilian Portuguese or Russian archives (enUS, enGB, ptBR or ruRU)", out)
        self.assertIn("Its languages: deDE, frFR.", out)

    def test_brazilian_copy(self):
        # CUSA00243 with English archives runs in enUS, as the American copy does.
        game = self.folder("CUSA00243", "gd", title="CUSA00243", langs=("enUS", "ptBR"))
        upd = self.folder("CUSA00243-UPDATE", "gp", "01.47", "CUSA00243", update=True, langs=())
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("CUSA00243 (Brazilian), languages enUS, ptBR", out)
        sys.path.insert(0, str(Path(__file__).resolve().parent / "ps4"))
        import ps4pack
        self.assertEqual(ps4pack.game_locale([game, upd]), "enUS")

    def test_polish_russian_copy(self):
        # CUSA00434 has only plPL and ruRU archives (issue 212): the game runs in Russian.
        game = self.folder("CUSA00434", "gd", title="CUSA00434", langs=("plPL", "ruRU"))
        upd = self.folder("CUSA00434-patch", "gp", "01.47", "CUSA00434", update=True, langs=())
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("CUSA00434 (European), languages plPL, ruRU", out)
        sys.path.insert(0, str(Path(__file__).resolve().parent / "ps4"))
        import ps4pack
        import stage_desktop_metadata as sdm
        self.assertEqual(ps4pack.game_locale([game, upd]), "ruRU")
        self.assertEqual(ps4pack.font_locales([game, upd]), ["plPL", "ruRU"])
        self.assertEqual(sdm.game_locale([Path(game), Path(upd)]), "ruRU")

    def test_brazilian_portuguese_only_copy(self):
        # A Brazilian copy with no English archives runs in Brazilian Portuguese (ptBR).
        game = self.folder("CUSA00243", "gd", title="CUSA00243", langs=("esMX", "ptBR"))
        upd = self.folder("CUSA00243-patch", "gp", "01.47", "CUSA00243", update=True, langs=())
        found, out = self.run_copy(game)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("CUSA00243 (Brazilian), languages esMX, ptBR", out)
        sys.path.insert(0, str(Path(__file__).resolve().parent / "ps4"))
        import ps4pack
        import stage_desktop_metadata as sdm
        self.assertEqual(ps4pack.game_locale([game, upd]), "ptBR")
        self.assertEqual(ps4pack.font_locales([game, upd]), ["esMX", "ptBR"])
        self.assertEqual(sdm.game_locale([Path(game), Path(upd)]), "ptBR")

    def test_brazilian_update_for_american_game(self):
        # A known region's update over another's game is taken, as the European one is.
        game = self.folder("CUSA00242", "gd")
        upd = self.folder("CUSA00243-patch", "gp", "01.47", "CUSA00243", update=True)
        found, out = self.run_copy(game, upd)
        self.assertEqual(found, [game, upd], out)
        self.assertIn("Your update is CUSA00243's (Brazilian), not CUSA00242's", out)

    def test_no_update(self):
        found, out = self.run_copy(self.folder("CUSA00242", "gd"))
        self.assertIsNone(found)
        self.assertIn("wrong-input update Your copy has no update", out)
        self.assertIn("The game alone (version 1.00) can't be played here", out)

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

    def test_play_refresh_says_when_listed_archives_are_gone(self):
        # Issue 290: a .nup's unpacked copy deleted after setup. Play's refresh lists nothing
        # again for a .nup, so it checks the list and stops with what is missing, before the
        # game stops at "Game check failed: line 7982" with no word.
        game = Path(self.switch())
        listing = self.root / "runtime"
        list_in_place([str(game / "romfs")], str(listing), str(listing / "romfs"))
        nup_file = self.root / "copy.nup"
        nup_file.write_bytes(b"NUP0")
        args = [sys.executable, "-B", str(HERE / "ps4" / "ps4game.py"), "--refresh",
                "--ps4", str(nup_file), "--out", str(listing)]
        fine = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(fine.returncode, 0, fine.stdout + fine.stderr)
        (game / "romfs" / "CPKs" / "Common.cpk").unlink()
        gone = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(gone.returncode, 1, gone.stdout + gone.stderr)
        self.assertIn(f"{game / 'romfs' / 'CPKs' / 'Common.cpk'} is missing", gone.stdout)

    def test_play_refresh_says_when_copy_has_no_first_archives(self):
        game = Path(self.switch())
        (game / "romfs" / "CPKs" / "ClientCommon.cpk").unlink()
        (game / "romfs" / "CPKs" / "Common.cpk").rename(game / "romfs" / "CPKs" / "common.cpk")
        listing = self.root / "runtime"
        args = [sys.executable, "-B", str(HERE / "ps4" / "ps4game.py"), "--refresh",
                "--ps4", str(game), "--out", str(listing)]
        result = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        # Another case is found all the same (the game looks it up in any case on Windows and macOS).
        self.assertIn("your copy has no ClientCommon.cpk (its CPKs folder)", result.stdout)

    def switch(self, magic=b"NSO0", last_patch=True, langs=("enUS",), romfs=True):
        d = self.root / "Diablo III 2.7.7"
        (d / "exefs").mkdir(parents=True)
        (d / "exefs" / "main").write_bytes(magic + bytes(60))
        if romfs:
            (d / "romfs" / "CPKs").mkdir(parents=True)
            (d / "romfs" / "Update" / "CPKs").mkdir(parents=True)
            for lang in langs:
                (d / "romfs" / "CPKs" / f"{lang}_Common.cpk").touch()
            for name in ("Common", "CoreCommon", "ClientCommon", "ServerCommon"):
                (d / "romfs" / "CPKs" / f"{name}.cpk").write_bytes(archive_header())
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
