"""No console data or emulator required. Set D3_DECOMP_DIR for C++ checks."""
import contextlib
import io
import os
from pathlib import Path
import runpy
import sys
import tempfile
import unittest
from unittest.mock import patch

import check


class CheckTests(unittest.TestCase):
    def test_first_difference_and_truncation(self):
        self.assertIsNone(check.difference(["one"], ["one"]))
        msg = check.difference(["one", "two", "three"], ["one", "other", "also"])
        self.assertIn("line 2", msg)
        self.assertIn("other", msg)
        self.assertNotIn("also", msg)
        for a, b in [(["x"], []), ([], ["x"])]:
            self.assertIn("<EOF>", check.difference(a, b))

    def test_reject_wrong_build_before_translation(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "bad"
            p.write_bytes(b"not an ELF")
            args = ["check", "--decomp", tmp, "--out", tmp + "/out", "--elf", str(p)]
            with patch.object(sys, "argv", args), contextlib.redirect_stderr(io.StringIO()) as err:
                self.assertEqual(check.main(), 2)
            self.assertIn("SHA-256", err.getvalue())
            self.assertFalse((p.parent / "out").exists())

    def test_mismatch_exit_and_text(self):
        # A synthetic failure exercises the reporter, not console fidelity.
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            args = ["check", "--case", "rng", "--out", str(out), "--decomp", tmp, "--elf", "unused"]
            with patch.object(sys, "argv", args), patch.object(check, "build"), \
                    patch.object(check, "candidate", return_value=["1 2 3"] * 64), \
                    patch.object(check, "Oracle") as oracle, contextlib.redirect_stdout(io.StringIO()) as log:
                oracle.return_value.run.return_value = ["1 2 3", "2 3 4"] + ["1 2 3"] * 62
                self.assertEqual(check.main(), 1)
            self.assertIn("line 2", log.getvalue())
            self.assertNotEqual((out / "decomp.txt").read_text(), (out / "switch.txt").read_text())


@unittest.skipUnless(os.environ.get("D3_DECOMP_DIR"), "set D3_DECOMP_DIR for C++ checks")
class SourceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Path(os.environ["D3_DECOMP_DIR"]).resolve()
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.exe = check.build(cls.root, Path(tmp.name))

    def trace(self, case, seed=42):
        lines = list(check.commands(case, seed))
        values = check.candidate(self.exe, lines)
        self.assertEqual(len(values), sum(s.startswith(case + " ") or s == case for s in lines))
        return [tuple(map(int, value.split())) for value in values]

    def test_rng(self):
        draws = self.trace("rng")
        self.assertEqual(len(draws), 64)
        self.assertEqual(draws, self.trace("rng"))
        self.assertNotEqual(draws, self.trace("rng", 0xffffffff))
        self.assertGreater(len(set(draws)), 1)

    def test_difficulty(self):
        commands = list(check.commands("difficulty", 42))[1:]
        rows = dict(zip(commands, self.trace("difficulty")))
        for tier in (17, 18, 19):  # Torment XIV–XVI
            self.assertEqual(rows[f"difficulty 70 0 {tier} 0"][0], 1)
            self.assertEqual(rows[f"difficulty 69 75 {tier} 0"][0], 0)
            self.assertEqual(rows[f"difficulty 70 0 {tier} 1"][0], 0)
            self.assertEqual(rows[f"difficulty 70 75 {tier} 1"][0], 1)

    def test_loot(self):
        rolls = self.trace("loot")
        self.assertEqual(len(rolls), 515)
        self.assertTrue(all(r[0] == -1 for r in rolls[:3]))
        self.assertTrue(all(r[0] >= 0 for r in rolls[3:5]))
        self.assertEqual(len({r[1:] for r in rolls[:5]}), 1)
        self.assertNotEqual(rolls[5][1:], rolls[4][1:])
        self.assertTrue(any(r[0] >= 0 for i, r in enumerate(rolls[3:]) if i % 16 >= 2))
        self.assertTrue(any(r[0] < 0 for r in rolls[5:]))

    def test_typed_sno(self):
        self.assertEqual([r[0] for r in self.trace("sno")],
                         [-1, -1, -1, -1, 103, 103, 101, 102, 101, -1, -1, -1])

    def test_desktop_fixed_slot(self):
        # #144 also involved registration, distinct from the runtime lookup.
        mod = runpy.run_path(str(self.root / "tools/desktop_sno_calls.py"))
        groups = mod["group_names"](self.root)
        catalog = mod["Catalog"]([(27, "G_Gold_Pickup"), (27, "G_GoldPickup")], groups)
        text = mod["build"](self.root, catalog, "synthetic").include
        self.assertIn('GLOBALSNO_PARTICLE_GOLD_PICKUP, PARTICLE_SNO, "G_GoldPickup",', text)


if __name__ == "__main__":
    unittest.main()
