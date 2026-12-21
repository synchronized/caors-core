# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""在已初始化的原生工具链上验证 CMake 探针，所有输入修改都在临时副本内。"""

from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import unittest


class CompilerChecks(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        cmake = Path(__file__).resolve().parents[1] / "cmake"
        shutil.copy(cmake / "caors_compiler_checks.cmake", self.root)
        shutil.copytree(cmake / "checks", self.root / "checks")
        (self.root / "CMakeLists.txt").write_text("""\
cmake_minimum_required(VERSION 3.23)
project(checks LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(before "${CMAKE_CXX_FLAGS}")
include(caors_compiler_checks.cmake)
if(NOT CMAKE_CXX_STANDARD EQUAL 17 OR NOT before STREQUAL CMAKE_CXX_FLAGS)
  message(FATAL_ERROR "parent settings changed")
endif()
caors_check_run(NAME sample SOURCE checks/sample.cpp
  FAILURE_MARKER SAMPLE_FAILED FAILURE_MESSAGE "sample rejected")
""", encoding="utf-8")
        self.sample = self.root / "checks/sample.cpp"
        self.sample.write_text('#include <cstdio>\nint main() { std::puts("CAORS_CHECK_PASSED"); }\n')

    def configure(self, *args, success=True):
        result = subprocess.run(
            ["cmake", "-G", "Ninja", "-S", ".", "-B", "out", "-DCMAKE_BUILD_TYPE=Release", *args],
            cwd=self.root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            encoding="utf-8", errors="replace")
        self.assertEqual(result.returncode == 0, success, result.stdout)
        return result.stdout

    def test_cache_and_failures(self):
        self.assertNotIn("（缓存）", self.configure())
        self.assertIn("sample 通过（缓存）", self.configure())
        changed = "-DCMAKE_CXX_FLAGS_RELEASE=-DNDEBUG -DPROBE_CHANGE"
        self.assertNotIn("（缓存）", self.configure(changed))
        self.sample.write_text('#include <cstdio>\nint main() { std::puts("SAMPLE_FAILED"); return 1; }\n')
        for _ in range(2):
            self.assertIn("sample rejected", self.configure(changed, success=False))
        self.sample.write_text("int main() { return 1; }\n")
        self.assertIn("无法确认运行结果", self.configure(changed, success=False))
        self.sample.write_text("#error test\n")
        self.assertIn("编译或链接失败", self.configure(changed, success=False))

    def test_cross(self):
        # 指定与宿主相同的目标系统，使用可直接执行的本机二进制模拟交叉工具链。
        system = "-DCMAKE_SYSTEM_NAME=" + platform.system()
        self.assertIn("sample 未验证", self.configure(system))
        emulator = f"-DCMAKE_CROSSCOMPILING_EMULATOR:STRING={Path(shutil.which('cmake')).as_posix()};-E;"
        self.assertIn("sample 通过", self.configure(system, emulator + "env"))
        self.assertIn("无法确认运行结果", self.configure(system, emulator + "false", success=False))

    def test_no_exceptions(self):
        log = self.configure("-DCMAKE_CXX_FLAGS_RELEASE=-DCAORS_FORCE_DISABLE_EXCEPTIONS")
        if "compiler identification is MSVC" in log:
            self.assertIn("coroutine_frame_cleanup 不适用", log)
        else:
            self.assertNotIn("coroutine_frame_cleanup", log)


if __name__ == "__main__":
    unittest.main()
