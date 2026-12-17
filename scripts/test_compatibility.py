# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""在本地验证实验矩阵、版本选择和工具链拒绝路径，无需安装编译器。"""

import json
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

import compatibility

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / ".github/actions"))
import toolchain


class CompatibilityTests(unittest.TestCase):
    def test_matrix(self):
        rows = compatibility.matrix("all", "")["include"]
        self.assertEqual(len(rows), 14)
        self.assertEqual(len({(r["compiler"], r["version"]) for r in rows}), 14)
        presets = json.loads((ROOT / "CMakePresets.json").read_bytes())
        for row in rows:
            for kind in ("configurePresets", "buildPresets", "testPresets"):
                self.assertIn(row["preset"], [p["name"] for p in presets[kind]])
            self.assertEqual([row], compatibility.matrix(row["compiler"], row["version"])["include"])
            if row["compiler"] == "clang-cl":
                self.assertIn(row["version"], toolchain.LLVM)
                expected = "14.41" if row["version"] == "18.1.8" else "14.44"
                self.assertEqual(row["toolset"], expected)
            if row["compiler"] == "msvc":
                self.assertIn(row["version"], toolchain.MSVC)
                self.assertEqual(row["toolset"], row["version"])

    def test_shared_candidates(self):
        rows = compatibility.matrix("all", "", "shared")["include"]
        self.assertEqual(len(rows), 8)
        presets = json.loads((ROOT / "CMakePresets.json").read_bytes())
        for row in rows:
            self.assertNotIn("static", row["preset"])
            for kind in ("configurePresets", "buildPresets", "testPresets"):
                self.assertIn(row["preset"], [p["name"] for p in presets[kind]])
        with self.assertRaises(ValueError):
            compatibility.matrix("emscripten", "", "shared")

    def test_performance_controls(self):
        rows = compatibility.matrix("all", "", "performance")["include"]
        self.assertEqual(len(rows), 6)
        for compiler in ("msvc", "clang-cl"):
            group = [r for r in rows if r["compiler"] == compiler]
            self.assertEqual({r["mode"] for r in group}, {"j2", "j4", "cache"})
            self.assertEqual(len({(r["preset"], r["version"], r["toolset"]) for r in group}), 1)
        with self.assertRaises(ValueError):
            compatibility.matrix("gcc", "14", "performance")

    def test_transfer(self):
        rows = compatibility.matrix("all", "", "transfer")["include"]
        self.assertEqual([(r["compiler"], r["mode"]) for r in rows],
                         [("msvc", "cache"), ("clang-cl", "cache")])
        self.assertTrue(compatibility.matrix("msvc", "14.38", "shared"))

    def test_incremental(self):
        seed = compatibility.matrix("all", "", "incremental")["include"]
        reuse = compatibility.matrix("all", "", "reuse")["include"]
        self.assertEqual([(r["compiler"], r["version"]) for r in reuse],
                         [("msvc", "14.41"), ("clang-cl", "20.1.8")])
        self.assertEqual(seed, [dict(row, mode=mode) for row in reuse for mode in ("seed", "j4")])
        with self.assertRaises(ValueError):
            compatibility.matrix("msvc", "14.44", "reuse")

    def test_filters(self):
        self.assertEqual(len(compatibility.matrix("clang", "")["include"]), 3)
        for compiler, version in [("clang", "17"), ("all", "$(false)"), ("unknown", "")]:
            with self.assertRaises(ValueError):
                compatibility.matrix(compiler, version)

    def test_version_boundaries(self):
        self.assertTrue(toolchain.matches("14.44.35207", "14.44", "14.38"))
        self.assertTrue(toolchain.matches("20.1.8", "", "18"))
        self.assertTrue(toolchain.matches("12.4", "12", "12.4.0"))
        self.assertFalse(toolchain.matches("12.2.0", "12", "12.4"))
        self.assertFalse(toolchain.matches("19.1.6", "19.1.7", "18"))
        self.assertFalse(toolchain.matches("14.41", "14.4", ""))
        for version in ("1 2", "18;exit", "14.", "-1", "1.2.3.4"):
            with self.assertRaises(ValueError):
                toolchain.numbers(version)

    def test_no_implicit_install(self):
        with patch.dict(os.environ, VERSION="18", MINIMUM="", INSTALL="false"), \
                patch.object(toolchain, "find", return_value=None), \
                patch.object(toolchain.subprocess, "run") as run:
            with self.assertRaises(RuntimeError):
                toolchain.setup("llvm")
            run.assert_not_called()

    def test_wrong_compiler_rejected(self):
        with patch.dict(os.environ, VERSION="18", MINIMUM="", INSTALL="true"), \
                patch.object(toolchain, "find", return_value=("19.1.7", "clang", "clang++")):
            with self.assertRaises(RuntimeError):
                toolchain.setup("llvm")


if __name__ == "__main__":
    unittest.main()
