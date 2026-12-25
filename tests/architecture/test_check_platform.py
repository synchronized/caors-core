# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""用最小正反例验证平台判断边界。"""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_platform import check


class PlatformCheckTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def test_directives_and_original_lines(self):
        self.write("src/caors/sample.cpp",
                   '/*\n#ifdef _WIN32\n*/\nR"(\n#if __linux__\n)"\n'
                   '#define MSG "__ANDROID__"\n#if CAORS_HAS_BACKGROUND_THREADS\n'
                   '#elif defined(\\\n__EMSCRIPTEN__)\n#endif\n#define OS _WIN32\n')
        self.assertEqual([item.split(" 请")[0] for item in check(self.root)], [
            "src/caors/sample.cpp:9: __EMSCRIPTEN__",
            "src/caors/sample.cpp:12: _WIN32",
        ])

    def test_exceptions_do_not_cover_unrelated_macros(self):
        self.write("include/caors/platform/detection.h", "#ifdef __APPLE__")
        self.write("tests/platform/system/system_test.cpp", "#ifdef __linux__")
        self.write("include/caors/base/export.h", "#if defined(_WIN32) || defined(__CYGWIN__)")
        self.write("tests/memory/pmr_boundary/boundary.h", "#ifdef _WIN32\n#elif __ANDROID__")
        errors = check(self.root)
        self.assertEqual(len(errors), 1)
        self.assertIn("boundary.h:2: __ANDROID__", errors[0])

    def test_cmake_strings_and_brackets(self):
        self.write("cmake/config.cmake.in",
                   'set(code [=[\nif(WIN32)\n]=])\nif("WIN32" STREQUAL "${CMAKE_SYSTEM_NAME}")')
        errors = check(self.root)
        self.assertEqual(len(errors), 1)
        self.assertIn("config.cmake.in:4: CMAKE_SYSTEM_NAME", errors[0])

    def test_cmake(self):
        self.write("CMakeLists.txt", 'if(caors_target_SYSTEM STREQUAL "Linux") # WIN32\n'
                   'elseif((FLAG OR OTHER) AND NOT\n EMSCRIPTEN)\nendif()')
        self.write("tests/cmake/build_consumer/CMakeLists.txt",
                   "if(NOT info_SYSTEM STREQUAL CMAKE_SYSTEM_NAME)\nelseif(WIN32)")
        errors = check(self.root)
        self.assertEqual(len(errors), 2)
        self.assertIn("CMakeLists.txt:2: EMSCRIPTEN", errors[0])
        self.assertIn("build_consumer/CMakeLists.txt:2: WIN32", errors[1])


if __name__ == "__main__":
    unittest.main()
