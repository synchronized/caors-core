# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors
"""验证构建文档检查能区分命令阶段、选项和运行时变量。"""

import unittest

from check_docs import check_build_examples


class BuildExamplesTest(unittest.TestCase):
    def errors(self, text):
        presets = {"cmake": {"dev"}, "cmake --build": {"dev"}, "ctest": {"unit"}}
        return list(check_build_examples("docs/guides/build.md", text, presets, {"CAORS_USE_LOG"}))

    def test_stage_and_line(self):
        errors = self.errors('cmake --preset dev\ncmake --build --preset "dev"\nctest --preset dev')
        self.assertEqual(len(errors), 1)
        self.assertIn("build.md:3 ctest", errors[0])
        self.assertTrue(self.errors("cmake --build --preset=unit"))

    def test_wrapper_default_and_explicit_action(self):
        self.assertFalse(self.errors("msvc.ps1 -Action build -Preset dev"))
        errors = self.errors("msvc.ps1 -Preset dev")
        self.assertEqual(len(errors), 1)
        self.assertIn("test 阶段", errors[0])

    def test_dynamic_names_and_option_table(self):
        self.assertFalse(self.errors('cmake --preset "$preset"\nctest --preset <preset>'))
        errors = self.errors("| `CAORS_USE_LOG` | OFF |\n| `CAORS_UNKNOWN` | ON |")
        self.assertEqual(len(errors), 1)
        self.assertIn("CAORS_UNKNOWN", errors[0])


if __name__ == "__main__":
    unittest.main()
