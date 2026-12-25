# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""构建 Android 安装包及消费者，或为模拟器构建静态测试程序。"""

import argparse
import os
from pathlib import Path
import subprocess

from android_tests import SUITES


def build(source, directory, options, *targets):
    subprocess.run(["cmake", "-S", source, "-B", directory, "-G", "Ninja", *options], check=True)
    command = ["cmake", "--build", directory]
    if targets:
        command.extend(["--target", *targets])
    subprocess.run(command, check=True)


def check_alignment(ndk, library):
    # 静态库本身没有加载段，检查将它链接进共享库的下游宿主。
    executable = "llvm-readelf.exe" if os.name == "nt" else "llvm-readelf"
    (tool,) = (ndk / "toolchains/llvm/prebuilt").glob(f"*/bin/{executable}")
    headers = subprocess.check_output([tool, "-W", "-l", library], text=True)
    loads = [line.split() for line in headers.splitlines() if line.lstrip().startswith("LOAD ")]
    if not loads or any(int(row[-1], 16) < 16384 or
                        (int(row[2], 16) - int(row[1], 16)) % 16384 for row in loads):
        raise RuntimeError(f"{library} 加载段未满足 16 KB 对齐要求")
    print(f"16 KB LOAD: {library}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("arm64", "emulator"))
    parser.add_argument("--build", type=Path, default=Path("build/android"))
    args = parser.parse_args()
    root = args.build.resolve()
    ndk = Path(os.environ["ANDROID_NDK_HOME"])
    toolchain = ndk / "build/cmake/android.toolchain.cmake"
    options = [
        f"-DCMAKE_TOOLCHAIN_FILE={toolchain}", "-DCMAKE_BUILD_TYPE=Release",
        "-DANDROID_PLATFORM=android-28", "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON",
    ]
    if args.mode == "emulator":
        build(".", root / "emulator", options + [
            "-DANDROID_ABI=x86_64", "-DANDROID_STL=c++_static", "-DCAORS_LIBRARY_TYPE=STATIC",
            "-DCAORS_BUILD_TESTING=ON", "-DCAORS_BUILD_EXAMPLE_TESTING=OFF",
            "-DCAORS_BUILD_EXAMPLES=OFF",
        ], *(f"caors_{suite}_test" for suite in SUITES))
        return

    options += ["-DANDROID_ABI=arm64-v8a", "-DANDROID_STL=c++_shared"]
    for linkage in ("SHARED", "STATIC"):
        directory = root / linkage
        prefix = directory / "sdk"
        shared = "ON" if linkage == "SHARED" else "OFF"
        # 默认模式不设置 BUILD_SHARED_LIBS，单独检验宿主显式关闭共享库的情况。
        override = [] if linkage == "SHARED" else ["-DBUILD_SHARED_LIBS=OFF"]
        build("tests/cmake/toolchain_consumer", directory / "toolchain", options + [
            f"-DCAORS_BUILD_SOURCE={Path.cwd()}", f"-DEXPECTED_LINKAGE={linkage}", *override,
        ])
        build(".", directory, options + [
            f"-DCAORS_LIBRARY_TYPE={linkage}", "-DCAORS_BUILD_TESTING=OFF",
            "-DCAORS_BUILD_EXAMPLES=OFF", f"-DCMAKE_INSTALL_PREFIX={prefix}",
        ])
        subprocess.run(["cmake", "--install", directory], check=True)
        build("tests/installed_package", directory / "consumer-build", options + [
            f"-DCAORS_INSTALLED_SHARED={shared}", f"-DCAORS_EXPECTED_PREFIX={prefix}",
            f"-DCMAKE_PREFIX_PATH={prefix}", f"-Dcaors_DIR={prefix}/lib/cmake/caors",
            f"-DCaorsBuild_DIR={prefix}/lib/cmake/CaorsBuild",
            "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH",
        ])
        if linkage == "SHARED":
            check_alignment(ndk, prefix / "lib/libcaors.so")
        check_alignment(ndk, directory / "consumer-build/consumer/libcaors_installed_shared_host.so")


if __name__ == "__main__":
    main()
