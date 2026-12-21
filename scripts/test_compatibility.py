# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""在本地验证实验矩阵和共享工具链引用，无需安装编译器。"""

import json
import re
from pathlib import Path
import unittest
from unittest.mock import patch

import compatibility

ROOT = Path(__file__).resolve().parents[1]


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
                self.assertRegex(row["version"], r"^\d+\.\d+\.\d+$")
                expected = "14.41" if row["version"] == "18.1.8" else "14.44"
                self.assertEqual(row["toolset"], expected)
            if row["compiler"] == "msvc":
                self.assertRegex(row["version"], r"^14\.\d+$")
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
        self.assertEqual(rows[0]["version"], "14.41")
        self.assertTrue(compatibility.matrix("msvc", "14.44", "static"))

    def test_incremental(self):
        seed = compatibility.matrix("all", "", "incremental")["include"]
        reuse = compatibility.matrix("all", "", "reuse")["include"]
        self.assertEqual([(r["compiler"], r["version"]) for r in reuse],
                         [("msvc", "14.41"), ("clang-cl", "20.1.8")])
        self.assertEqual(seed, [dict(row, mode=mode) for row in reuse for mode in ("seed", "j4")])
        with self.assertRaises(ValueError):
            compatibility.matrix("msvc", "14.44", "reuse")

    def test_experiment_inputs(self):
        base, head = "a" * 40, "b" * 40
        for baseline, run in [("", "12"), ("abc", "12"), (head, "12"),
                              (base, ""), (base, "0"), (base, "12/3")]:
            with self.subTest(baseline=baseline, run=run), self.assertRaises(ValueError):
                compatibility.check_experiment("reuse", baseline, head, run)

    @patch("compatibility.subprocess.check_output")
    @patch("compatibility.subprocess.run")
    def test_experiment_baseline(self, ancestry, diff):
        base, head = "a" * 40, "b" * 40
        ancestry.return_value.returncode = 1
        with self.assertRaisesRegex(ValueError, "祖先"):
            compatibility.check_experiment("incremental", base, head, "")
        diff.assert_not_called()
        ancestry.return_value.returncode = 0
        diff.return_value = "CMakePresets.json"
        with self.assertRaisesRegex(ValueError, "CMakePresets"):
            compatibility.check_experiment("reuse", base, head, "123")
        diff.return_value = ""
        compatibility.check_experiment("reuse", base, head, "123")
        ancestry.assert_called_with(["git", "merge-base", "--is-ancestor", base, head])

    def test_filters(self):
        self.assertEqual(len(compatibility.matrix("clang", "")["include"]), 3)
        for compiler, version in [("clang", "17"), ("all", "$(false)"), ("unknown", "")]:
            with self.assertRaises(ValueError):
                compatibility.matrix(compiler, version)

    def test_shared_actions(self):
        actions = set()
        commits = set()
        for workflow in (ROOT / ".github/workflows").glob("*.yml"):
            for line in workflow.read_text(encoding="utf-8").splitlines():
                if "uses: synchronized/caors-ci/" in line:
                    match = re.search(r"actions/setup-([a-z]+)@([a-f0-9]{40})(?:\s|$)", line)
                    self.assertIsNotNone(match, line)
                    actions.add(match[1])
                    commits.add(match[2])
        self.assertEqual(actions, {"msvc", "gcc", "llvm", "emscripten"})
        self.assertEqual(len(commits), 1)


if __name__ == "__main__":
    unittest.main()
