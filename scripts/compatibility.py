# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""输出实验矩阵，或在 GitHub Runner 中执行单个兼容性验证步骤。"""

import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

VERSIONS = {
    "msvc": ["14.30", "14.38", "14.41", "14.44"],
    "clang-cl": ["18.1.8", "19.1.7", "20.1.8"],
    "gcc": ["12.4", "13", "14"],
    "clang": ["18", "19", "20"],
    "emscripten": ["5.0.6"],
}


# 最低候选和日常候选只代表实验范围，尚不足以声明正式支持。
SHARED = {"msvc": ("14.38", "14.41"), "clang-cl": ("18.1.8", "20.1.8"),
          "gcc": ("12.4", "14"), "clang": ("18", "19")}


def check_experiment(experiment, baseline, target, seed_run):
    if experiment not in ("incremental", "reuse"):
        return
    if not re.fullmatch("[0-9a-f]{40}", baseline) or baseline == target:
        raise ValueError("baseline 须为不同于目标提交的完整小写 SHA")
    if experiment == "reuse" and not re.fullmatch("[1-9][0-9]*", seed_run):
        raise ValueError("reuse 须指定预热工作流的 seed_run 数字 ID")
    if subprocess.run(["git", "merge-base", "--is-ancestor", baseline, target]).returncode:
        raise ValueError("基线必须是目标的祖先提交")
    changed = subprocess.check_output(
        ["git", "diff", "--name-only", baseline, target, "--", "CMakePresets.json",
         ".github/actions/setup-dependencies", "cmake/CaorsBuild.cmake",
         "cmake/caors_dependency_catalog.cmake"], text=True)
    if changed:
        raise ValueError("基线与目标的预设或依赖输入不同，无法对照：\n" + changed)


def matrix(compiler, version, experiment="static"):
    if experiment not in ("static", "shared", "performance", "transfer", "incremental", "reuse"):
        raise ValueError("未知实验类型")
    rows = []
    for name, versions in VERSIONS.items():
        if compiler not in ("all", name):
            continue
        windows = name in ("msvc", "clang-cl")
        platform = "windows" if windows else "linux"
        preset = "emscripten" if name == "emscripten" else f"{platform}-{name}"
        for value in versions:
            if version and value != version:
                continue
            # 14.44 STL 要求 Clang 19+。保留 clang-cl 18 搭配 14.41 的独立验证。
            toolset = value if name == "msvc" else ""
            if name == "clang-cl":
                toolset = "14.41" if value == "18.1.8" else "14.44"
            if experiment == "shared" and value not in SHARED.get(name, ()):
                continue
            modes = [experiment]
            if experiment in ("incremental", "reuse"):
                if (name, value) not in (("msvc", "14.41"), ("clang-cl", "20.1.8")):
                    continue
                modes = ["seed", "j4"] if experiment == "incremental" else ["cache"]
            elif experiment in ("performance", "transfer"):
                if not windows or value != SHARED[name][-1]:
                    continue
                modes = ["cache"] if experiment == "transfer" else ["j2", "j4", "cache"]
            for mode in modes:
                suffix = "-release" if mode == "shared" else "-static-release"
                rows.append(dict(compiler=name, version=value, toolset=toolset, preset=preset + suffix,
                                 mode=mode, os="windows-2022" if windows else "ubuntu-24.04",
                                 container="debian:13" if (name, value) == ("gcc", "12.4") else ""))
    if not rows:
        raise ValueError("无此实验组合，请使用矩阵中列出的版本")
    return {"include": rows}


def summary(text):
    print(text, flush=True)
    if path := os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(path, "a", encoding="utf-8") as file:
            print(text, file=file)


def run(*args):
    subprocess.run(list(map(str, args)), check=True)


def probe():
    # 同一编译器搭配不同标准库时应能区分结果。
    Path("build").mkdir(exist_ok=True)
    source = Path("build/compatibility.cpp")
    source.write_text("""#define STR(x) #x
#define STRINGIFY(x) STR(x)
#include <version>
""" + Path("cmake/checks/cxx20.cpp").read_text(encoding="utf-8") + """#if defined(_MSVC_STL_VERSION)
#pragma message("CAORS_STL MSVC " STRINGIFY(_MSVC_STL_VERSION) "." STRINGIFY(_MSVC_STL_UPDATE))
#elif defined(_LIBCPP_VERSION)
#pragma message("CAORS_STL libc++ " STRINGIFY(_LIBCPP_VERSION))
#elif defined(__GLIBCXX__)
#pragma message("CAORS_STL libstdc++ " STRINGIFY(_GLIBCXX_RELEASE) "." STRINGIFY(__GLIBCXX__))
#else
#error unknown standard library
#endif
""", encoding="utf-8")
    flags = ["/nologo", "/std:c++20", "/EHsc", "/Zs"] if os.name == "nt" else ["-std=c++20", "-fsyntax-only"]
    compiler = "em++" if os.environ["PRESET"].startswith("emscripten") else os.environ["CXX"]
    cmd = [compiler, *flags, str(source)]
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    print(result.stdout)
    result.check_returncode()
    info = re.search(r"CAORS_STL [a-zA-Z0-9+ .]+", result.stdout)
    if not info:
        raise RuntimeError("未能确认实际标准库")
    summary("- " + info[0])


def execute(stage, preset):
    web = preset.startswith("emscripten")
    build = Path("build") / preset
    if stage == "probe":
        probe()
    elif stage == "configure":
        if web:
            run("emcmake", "cmake", "--preset", preset, "-G", "Ninja")
        else:
            run("cmake", "--preset", preset, "-DCMAKE_C_COMPILER:FILEPATH=" + os.environ["CC"],
                "-DCMAKE_CXX_COMPILER:FILEPATH=" + os.environ["CXX"])
        config = next((build / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake")).read_text(encoding="utf-8")
        fields = re.findall(r'set\(CMAKE_CXX_COMPILER(?:_ID|_VERSION)? "([^"]+)"', config)
        summary("- CMake C++ " + " · ".join(fields))
    elif stage == "build":
        # Ninja 收集多个独立编译错误，最终非零退出仍会阻止测试和安装。
        run("cmake", "--build", "--preset", preset, "--", "-k", "0")
    elif stage == "test":
        run("ctest", "--preset", preset, "--timeout", "120", "--no-tests=error", "--output-on-failure")
    elif stage == "install" and web:
        prefix = Path("build/web-installed").resolve()
        run("cmake", "--install", build, "--prefix", prefix)
        for phase in ("original", "relocated"):
            if phase == "relocated":
                prefix = prefix.rename(prefix.with_name("web-relocated"))
            consumer = "build/web-consumer-" + phase
            run("emcmake", "cmake", "-S", "tests/web/consumer", "-B", consumer, "-G", "Ninja",
                f"-Dcaors_DIR={prefix}/lib/cmake/caors", "-DCMAKE_CXX_FLAGS=-fexceptions",
                "-DCMAKE_EXE_LINKER_FLAGS=-sDISABLE_EXCEPTION_CATCHING=0")
            run("cmake", "--build", consumer)
            run("ctest", "--test-dir", consumer, "--output-on-failure", "--timeout", "60", "--no-tests=error")
    elif stage == "install":
        run("cmake", f"-DCAORS_PRODUCER_BUILD_DIR={build}",
            "-DCAORS_INSTALL_PREFIX=build/installed-package/prefix",
            "-DCAORS_CONSUMER_BUILD_DIR=build/installed-package/consumer",
            "-DCAORS_RELOCATION_PREFIX=build/installed-package/relocated-prefix",
            "-DCAORS_RELOCATED_CONSUMER_BUILD_DIR=build/installed-package/relocated-consumer",
            "-DCAORS_BUILD_CONFIG=Release", "-DCAORS_SHARED=" + ("OFF" if "-static-" in preset else "ON"),
            "-P", "cmake/caors_verify_installed_package.cmake")
    else:
        raise ValueError(stage)


if __name__ == "__main__":
    stage = sys.argv[1]
    if stage == "matrix":
        check_experiment(os.environ["EXPERIMENT"], os.getenv("BASELINE", ""),
                         os.getenv("GITHUB_SHA", "HEAD"), os.getenv("SEED_RUN", ""))
        print(json.dumps(matrix(os.environ["COMPILER"], os.getenv("VERSION", ""), os.environ["EXPERIMENT"])))
    else:
        start = time.monotonic()
        result = "失败"
        try:
            execute(stage, os.environ["PRESET"])
            result = "通过"
        finally:
            summary(f"- {stage} {result}，耗时 {time.monotonic() - start:.1f} 秒")
