# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""检查模块及适配器间的字面量 include，规则见 ALLOWED、ADAPTERS 与 EXTRA_INCLUDES。"""

import argparse
from pathlib import Path
import re
import sys


ALLOWED = {
    "base": set(),
    "profiling": set(),
    "platform": {"base"},
    "memory": {"base", "platform"},
    "containers": {"base", "memory"},
    "identity": {"base", "memory", "containers"},
    "core": {"base", "memory", "containers"},
    "data": {"base", "memory", "containers", "identity", "core"},
    "math": {"base", "platform", "glm"},
    "diagnostics": {"base", "memory", "containers", "core"},
    "execution": {"base", "platform", "memory", "containers", "core"},
    "events": {"base", "memory", "containers", "core", "identity"},
    "background": {"base", "memory", "core", "execution"},
    "async": {"base", "memory", "core", "execution"},
    "jobs": {"base", "memory", "containers", "core", "execution"},
    "meta": {"base", "memory", "containers", "identity", "core", "data"},
    "serialization": {"base", "memory", "containers", "identity", "core", "data", "meta"},
}

# Integration 根据来源文件应用适配器规则，共用数学登记模板也单独检查。
ADAPTERS = {
    "math_type_declaration": {"math", "identity"},
    "math_meta": {"math", "meta", "identity", "integration/math_type_declaration", "integration/detail/math_types"},
    "math_serialization": {"meta", "serialization", "integration/math_type_declaration", "integration/detail/math_types"},
    "detail/math_types": {"meta", "integration/math_type_declaration"},
    "background_async": {"async", "background"},
    "await_job": {"async", "jobs"},
    "events_execution": {"events", "execution"},
    "events_async": {"events", "async"},
    "execution_diagnostics": {"execution", "diagnostics"},
    "jobs_diagnostics": {"jobs", "diagnostics"},
    "memory_diagnostics": {"memory", "diagnostics"},
    "memory_containers": {"memory", "containers"},
}

# 局部例外按发起引用的文件和目标头逐项审核。
EXTRA_INCLUDES = {
    # 宿主与 Worker 的编译分支只使用平台检测宏，不引入平台服务。
    "include/caors/background/compute_module.h": {"include/caors/platform/detection.h"},
    "src/caors/background/web_backend.cpp": {"include/caors/platform/detection.h"},
    # 仅同步实现段可引用埋点头，禁止在公共模板和内联定义中传播采集配置。
    "src/caors/execution/bounded_queue.cpp": {"include/caors/profiling/profiling.h"},
    "src/caors/execution/thread_pool.cpp": {"include/caors/profiling/profiling.h"},
    "src/caors/jobs/scheduler.cpp": {"include/caors/profiling/profiling.h"},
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


def source_lines(path, *, mask_strings=False):
    def clean(match):
        token = match[0]
        if mask_strings or token.startswith(("/", 'R"')):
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
    yield from zip(numbers, TOKENS.sub(clean, "\n".join(lines)).split("\n"))


def includes(path):
    for number, line in source_lines(path):
        match = INCLUDE.match(line)
        if match:
            quoted, angled = match.groups()
            yield number, quoted or angled, quoted is not None


def check(root):
    public = root / "include" / "caors"
    private = root / "src" / "caors"
    errors = []

    def scan(path, owner, allowed, extra_includes, via=(), ancestors=()):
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
                    if dependency == "integration" and owner.startswith("integration/"):
                        dependency = Path(*parts).with_suffix("").as_posix()
                elif len(parts) == 1 and (public / target.stem).is_dir():
                    dependency = target.stem
                elif target.is_file() and target != path and target not in ancestors:
                    # config.h 等公共入口按调用模块展开，避免以转发头绕过规则。
                    scan(target, owner, allowed, extra_includes, (*via, site), (*ancestors, path))
                    continue
                else:
                    continue
            if dependency != owner and dependency not in allowed:
                location = " -> ".join((*via, site))
                errors.append(f"{location}: {owner} -> {dependency} (#include {name})")

    for module in (*ALLOWED, "integration"):
        for tree in (public, private):
            for path in sorted((tree / module).rglob("*")):
                if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                    continue
                if module == "integration":
                    adapter = path.relative_to(tree / module).with_suffix("").as_posix()
                    if adapter not in ADAPTERS:
                        errors.append(f"{path.relative_to(root).as_posix()}: 未登记适配器依赖规则")
                        continue
                    scan(path, f"integration/{adapter}", ADAPTERS[adapter], ())
                else:
                    exceptions = EXTRA_INCLUDES.get(path.relative_to(root).as_posix(), ())
                    scan(path, module, ALLOWED[module], exceptions)
        umbrella = public / f"{module}.h"
        if umbrella.is_file():
            # Integration 只通过各适配器入口组合，聚合头也不能绕过依赖检查。
            scan(umbrella, module, ALLOWED.get(module, set()), ())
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
