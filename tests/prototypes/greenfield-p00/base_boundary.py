# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""核对 v0.9.0 中候选 Base 原语的文字 include 闭包，含实现私有头。"""

import argparse
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[3]
public = root / "include"
base = public / "caors/base"
source = root / "src/caors/base"
headers = {base / f"{name}.h" for name in ("assert", "error", "export", "result", "sha256")}
implementations = {source / f"{name}.cpp" for name in ("assert", "error", "sha256")}
include = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)


def violations(extra):
    failures = []
    for path in sorted(headers | implementations):
        content = path.read_text(encoding="utf-8")
        if extra and path == extra[0]:
            content += f'\n#include "{extra[1]}"\n'
        for name in include.findall(content):
            if name.startswith("glm/"):
                failures.append((path, name))
                continue
            target = (path.parent / name).resolve()
            if not target.is_file():
                target = (public / name).resolve()
            if (target.is_file() or name.startswith("caors/")) and target not in headers:
                failures.append((path, name))
    return failures


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--negative-controls", action="store_true")
    args = parser.parse_args()
    unexpected = violations(None)
    if unexpected:
        print(unexpected)
        return 1
    if args.negative_controls:
        for path, name in [(base / "result.h", "glm/glm.hpp"),
                           (source / "error.cpp", "caors/base/memory_resource.h")]:
            assert violations((path, name)) == [(path, name)]
            print(f"detected: {path.relative_to(root)} -> {name}")
    print(f"checked: {len(headers)} public headers, {len(implementations)} implementations")
    return 0


if __name__ == "__main__":
    sys.exit(main())
