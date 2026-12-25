# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""在指定的 Android 设备上运行静态链接的 CAORS 专项测试。"""

import argparse
from pathlib import Path
import subprocess
import uuid


SUITES = (
    "platform_system",
    "memory_virtual_arena",
    "execution_thread_pool",
    "async_runtime",
    "background",
    "integration_background_async",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="CMake 构建目录")
    parser.add_argument("--serial", required=True, help="adb 设备序列号")
    parser.add_argument("--page-size", type=int, choices=(4096, 16384), required=True)
    parser.add_argument("--adb", default="adb")
    args = parser.parse_args()

    def adb(*command, capture=False, timeout=30):
        return subprocess.run(
            [args.adb, "-s", args.serial, *command],
            check=True, timeout=timeout, stdout=subprocess.PIPE if capture else None,
        ).stdout

    binaries = [args.build / "tests" / f"caors_{suite}_test" for suite in SUITES]
    for binary in binaries:
        if not binary.is_file():
            parser.error(f"缺少测试程序 {binary}")
    page = adb("shell", "getconf", "PAGE_SIZE", capture=True).strip()
    if page != str(args.page_size).encode():
        parser.error(f"设备实际页大小 {page!r} 与预期 {args.page_size} 不符")

    # 仅清理本次创建的目录，避免多次验收相互影响。
    remote = "/data/local/tmp/caors-" + uuid.uuid4().hex
    adb("shell", "mkdir", remote)
    try:
        for binary in binaries:
            print(f"[{args.serial}, {args.page_size}] {binary.name}", flush=True)
            target = f"{remote}/{binary.name}"
            adb("push", str(binary), target)
            adb("shell", "chmod", "700", target)
            adb("shell", target, timeout=120)
    finally:
        adb("shell", "rm", "-rf", remote)


if __name__ == "__main__":
    main()
