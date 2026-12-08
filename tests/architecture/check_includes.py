# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""检查基础模块源码中的字面量 include，规则见 greenfield/architecture.md 第 4 节。"""

import argparse
from pathlib import Path
import re
import sys


ALLOWED = {
    "base": set(),
    "platform": {"base"},
    "memory": {"base", "platform"},
    "containers": {"base", "memory"},
    "identity": {"base", "memory", "containers"},
    "core": {"base", "memory", "containers"},
    "data": {"base", "memory", "containers", "identity", "core"},
    "meta": {"base", "memory", "containers", "identity", "core", "data"},
    "serialization": {"base", "memory", "containers", "identity", "core", "data", "meta"},
}
# 平台取熵与实际对象类型是两个局部例外，按发起引用的文件审核。
EXTRA_INCLUDES = {
    "src/caors/identity/guid/guid.cpp": {"include/caors/platform/secure_random.h"},
    "include/caors/core/owned_object.h": {"include/caors/identity/type_id.h"},
}
SOURCE_SUFFIXES = {".h", ".hpp", ".hh", ".inl", ".ipp", ".tpp", ".c", ".cc", ".cpp", ".cxx"}

# 去掉注释和原始字符串，保留行号以及 include 中的引号。
TOKENS = re.compile(
    r'R"([^\s()\\]{0,16})\(.*?\)\1"|//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'
    r"'(?:\\.|[^'\\\n])*'",
    re.DOTALL,
)
INCLUDE = re.compile(r'^\s*#\s*include\s*(?:"([^"]+)"|<([^>]+)>)')


def includes(path):
    def clean(match):
        token = match[0]
        if token.startswith(("/", 'R"')):
            return " " + "\n" * token.count("\n")
        return token

    # 预处理先拼接续行再移除注释，诊断仍指向原文件中指令的首行。
    lines = []
    numbers = []
    for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        if lines and lines[-1].endswith("\\"):
            lines[-1] = lines[-1][:-1] + line
        else:
            lines.append(line)
            numbers.append(number)
    for number, line in zip(numbers, TOKENS.sub(clean, "\n".join(lines)).split("\n")):
        match = INCLUDE.match(line)
        if match:
            quoted, angled = match.groups()
            yield number, quoted or angled, quoted is not None


def check(root):
    public = root / "include" / "caors"
    private = root / "src" / "caors"
    errors = []

    def scan(path, owner, extra_includes, via=(), ancestors=()):
        for line, name, quoted in includes(path):
            site = f"{path.relative_to(root).as_posix()}:{line}"
            if name.startswith("glm/"):
                dependency = "glm"
            else:
                local = path.parent / name
                target = (local if quoted and local.is_file() else public.parent / name).resolve()
                for tree in (public, private):
                    if tree in target.parents:
                        parts = target.relative_to(tree).parts
                        break
                else:
                    continue
                if len(parts) > 1 and parts[0] != "detail":
                    if target.relative_to(root).as_posix() in extra_includes:
                        continue
                    dependency = parts[0]
                elif len(parts) == 1 and (public / target.stem).is_dir():
                    dependency = target.stem
                elif target.is_file() and target != path and target not in ancestors:
                    # config.h 等公共入口按调用模块展开，避免以转发头绕过规则。
                    scan(target, owner, extra_includes, (*via, site), (*ancestors, path))
                    continue
                else:
                    continue
            if dependency != owner and dependency not in ALLOWED[owner]:
                location = " -> ".join((*via, site))
                errors.append(f"{location}: {owner} -> {dependency} (#include {name})")

    for module in ALLOWED:
        for tree in (public, private):
            for path in sorted((tree / module).rglob("*")):
                if path.is_file() and path.suffix in SOURCE_SUFFIXES:
                    scan(path, module, EXTRA_INCLUDES.get(path.relative_to(root).as_posix(), ()))
        umbrella = public / f"{module}.h"
        if umbrella.is_file():
            scan(umbrella, module, ())
    return errors


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    root = parser.parse_args().root.resolve()
    if not (root / "include/caors/base").is_dir():
        parser.error(f"未找到 CAORS Base 源码目录: {root}")
    failures = check(root)
    if failures:
        print("\n".join(failures), file=sys.stderr)
    sys.exit(bool(failures))
