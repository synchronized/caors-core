# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""普通代码使用平台或能力宏。原生判断仅保留在检测、独立验证及 ABI 边界。"""

from pathlib import Path
import re
import sys

from check_includes import SOURCE_SUFFIXES, source_lines


# 导出夹具独立于被测平台 API，只允许 Windows 符号可见性分支。
EXPORTS = {
    "examples/serialization/scene/module.h",
    "tests/events/shared_dispatcher/fixture.h",
    "tests/installed_package/consumer/shared_host.cpp",
    "tests/memory/pmr_boundary/boundary.h",
    "tests/meta/module_lifetime/fixture.h",
    "tests/meta/plugin_identity/plugin_identity_test_support.h",
    "tests/platform/callback_lifetime/module.cpp",
    "tests/serialization/plugin_lifetime/fixture.h",
}
NATIVE = re.compile(
    r"\b(?:_WIN32|_WIN64|__CYGWIN__|__EMSCRIPTEN__|__ANDROID__|__linux__|__APPLE__|"
    r"__unix__|__FreeBSD__|__MACH__|TARGET_OS_\w+|__wasm(?:32|64)__|__x86_64__|"
    r"__i386__|__aarch64__|__arm__|__riscv|_M_(?:X64|IX86|ARM64|ARM))\b"
)
DIRECTIVE = re.compile(r"^\s*#\s*(?:if|ifdef|ifndef|elif|elifdef|elifndef|define)\b")
CMAKE_NATIVE = re.compile(r"\b(?:WIN32|EMSCRIPTEN|ANDROID|APPLE|UNIX|CMAKE_SYSTEM_NAME)\b")
CMAKE_TOKEN = re.compile(
    r'#?\[(=*)\[.*?\]\1\]|#[^\n]*|"(?:\\.|[^"\\])*"|'
    r'(?P<branch>(?im:^[ \t]*(?:else)?if[ \t]*\())|[()]|\w+', re.DOTALL
)


def cmake_conditions(text):
    # 保留跨行和嵌套括号，忽略注释、字面量和嵌入脚本。
    depth = 0
    for token in CMAKE_TOKEN.finditer(text):
        value = token[0]
        if not depth and token["branch"]:
            line = text.count("\n", 0, token.start()) + 1
            depth = 1
            macros = set()
        elif depth:
            if value == "(":
                depth += 1
            elif value == ")":
                depth -= 1
                if not depth:
                    yield line, macros
            elif value.startswith('"'):
                macros.update(key for key in re.findall(r"\$\{(\w+)\}", value)
                              if CMAKE_NATIVE.fullmatch(key))
            elif CMAKE_NATIVE.fullmatch(value):
                macros.add(value)


def check(root):
    errors = []
    paths = [root / "CMakeLists.txt"]
    for folder in ("include", "src", "examples", "tests", "benchmarks", "cmake"):
        paths.extend(sorted((root / folder).rglob("*")))
    for path in paths:
        if not path.is_file():
            continue
        name = path.relative_to(root).as_posix()
        if path.suffix in SOURCE_SUFFIXES:
            if name in ("include/caors/platform/detection.h", "tests/platform/system/system_test.cpp"):
                continue
            allowed = {"_WIN32"} if name in EXPORTS else set()
            if name == "include/caors/base/export.h":
                allowed = {"_WIN32", "__CYGWIN__"}
            for line, text in source_lines(path, mask_strings=True):
                if DIRECTIVE.match(text):
                    for macro in sorted(set(NATIVE.findall(text)) - allowed):
                        errors.append(f"{name}:{line}: {macro} 请使用 CAORS_PLATFORM_*、CAORS_ARCH_* 或 CAORS_HAS_*")
        elif path.name == "CMakeLists.txt" or path.name.endswith((".cmake", ".cmake.in")):
            # 工具链及消费契约用 CMake 自身的值独立核对探测结果。
            allowed = {
                "tests/cmake/toolchain_consumer/CMakeLists.txt": {"CMAKE_SYSTEM_NAME", "ANDROID"},
                "tests/cmake/build_consumer/CMakeLists.txt": {"CMAKE_SYSTEM_NAME"},
                "tests/installed_package/background_worker/CMakeLists.txt": {"CMAKE_SYSTEM_NAME"},
            }.get(name, set())
            text = path.read_text(encoding="utf-8-sig")
            for line, macros in cmake_conditions(text):
                for macro in sorted(macros - allowed):
                    errors.append(f"{name}:{line}: {macro} 请使用探测结果或 CAORS_TARGET_SYSTEM")
    return errors


if __name__ == "__main__":
    failures = check(Path(__file__).resolve().parents[2])
    if failures:
        print("\n".join(failures), file=sys.stderr)
    sys.exit(bool(failures))
