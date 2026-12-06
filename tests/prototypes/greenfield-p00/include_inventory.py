# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""列出 v0.9.0 的文字 include 边；目录名用于描述现状，不代表候选模块归属。"""

import csv
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[3]
public = root / "include"
pattern = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(("source", "visibility", "destination", "cross_detail"))
for tree in ("include/caors", "src/caors"):
    for path in sorted((root / tree).rglob("*")):
        if path.suffix not in (".h", ".hpp", ".cpp", ".in"):
            continue
        source = path.relative_to(root)
        visibility = "public" if source.parts[0] == "include" and "detail" not in source.parts else "private"
        for name in pattern.findall(path.read_text(encoding="utf-8")):
            target = (path.parent / name).resolve()
            if not target.is_file():
                target = (public / name).resolve()
            if target.is_relative_to(root) and target.is_file():
                dest = target.relative_to(root)
                cross_detail = "detail" in dest.parts and source.parts[2] != dest.parts[2]
                writer.writerow((source.as_posix(), visibility, dest.as_posix(), int(cross_detail)))
            elif name.startswith(("glm/", "caors/")):
                writer.writerow((source.as_posix(), visibility, name, ""))
