# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors
"""在仓库根目录检查 Markdown 内联链接、标题、分类入口、构建命令和已撤销的接口。"""

import argparse
import json
import re
import subprocess
import sys
import unicodedata
from pathlib import Path
from urllib.parse import unquote


def slug(title):
    title = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", title).strip().lower()
    return "".join(c for c in title if c in "_- " or
                   unicodedata.category(c)[0] in "LMN").replace(" ", "-")


def build_contract():
    presets = json.loads(Path("CMakePresets.json").read_text(encoding="utf-8"))
    names = {
        command: {p["name"] for p in presets[group] if not p.get("hidden")}
        for command, group in (("cmake", "configurePresets"), ("cmake --build", "buildPresets"),
                               ("ctest", "testPresets"))
    }
    # 只检查构建指南常用选项表中的显式声明，不推断动态生成的缓存项。
    options = set()
    for path in (Path("CMakeLists.txt"), *Path("cmake").glob("*.cmake")):
        text = path.read_text(encoding="utf-8")
        options.update(re.findall(r"^\s*option\(\s*(CAORS_\w+)\b", text, re.M | re.I))
        options.update(re.findall(
            r"^\s*set\(\s*(CAORS_\w+)\s+[^)]*?\bCACHE\s+(?:BOOL|STRING|PATH|FILEPATH)\b",
            text, re.M | re.I))
    return names, options


def check_build_examples(name, content, presets, options):
    """仅检查具体名称，保留脚本变量和占位符。"""
    for number, line in enumerate(content.splitlines(), 1):
        for cmd, preset in re.findall(
                r"""\b(cmake(?: --build)?|ctest) --preset(?:=| +)["']?([\w.-]+)(?=[\s`"';]|$)""", line):
            if preset not in presets[cmd]:
                yield f"{name}:{number} {cmd} 无可用预设 {preset}"
        wrapper = re.search(r"\bmsvc\.ps1\s+([^`;]+)", line, re.I)
        if wrapper:
            value = re.search(r"""-Preset\s+["']?([\w.-]+)(?=[\s"']|$)""", wrapper[1], re.I)
            action = re.search(r"-Action\s+(\w+)", wrapper[1], re.I)
            if value:
                mode = action[1].lower() if action else "all"
                steps = {"configure": "cmake", "build": "cmake --build", "test": "ctest"}
                for step, cmd in steps.items():
                    if mode in ("all", step) and value[1] not in presets[cmd]:
                        yield f"{name}:{number} msvc.ps1 的 {step} 阶段无可用预设 {value[1]}"
        if name == "docs/guides/build.md":
            row = re.match(r"\|\s*`(CAORS_\w+)`\s*\|", line)
            if row and row[1] not in options:
                yield f"{name}:{number} 找不到构建选项 {row[1]}"


def prepare_examples(output):
    """提取手册中的独立程序，供安装包消费测试使用。"""
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise SystemExit(f"请使用空的示例输出目录 {output}")

    def block(name, language="cpp"):
        source = Path("docs", name + ".md").read_text(encoding="utf-8")
        blocks = re.findall(rf"^```{language}\n(.*?)^```", source, re.M | re.S)
        if language == "cpp":
            blocks = [code for code in blocks if "int main(" in code]
        if len(blocks) != 1:
            raise SystemExit(f"{name} 需要一个独立的 {language} 示例")
        return blocks[0]

    intro = "guides/getting-started"
    cmake = block(intro, "cmake")
    cmake += "\nenable_testing()\nadd_test(NAME hello COMMAND hello)\n"
    (output / "main.cpp").write_bytes(block(intro).encode())
    for name, component in [
        ("diagnostics", "diagnostics"),
        ("memory", "memory"),
        ("meta/type", "meta"),
        ("serialization/plan", "serialization_native"),
    ]:
        target = f"example_{component}"
        if component == "meta":
            source = Path("docs/reference/meta/type.md").read_text(encoding="utf-8")
            snippets = re.findall(r"^<!-- example:meta -->\n^```cpp\n(.*?)^```", source, re.M | re.S)
            if len(snippets) != 1:
                raise SystemExit("类型参考需要一个标记为 example:meta 的示例")
            code = ("#include <caors/meta/registry_builder.h>\n"
                    "#include <caors/meta/property.h>\n"
                    "#include <caors/meta/method.h>\n"
                    "int main() {\n" + snippets[0] + "}\n")
        else:
            code = block("reference/" + name)
        (output / f"{target}.cpp").write_bytes(code.encode())
        cmake += (
            f"find_package(caors CONFIG REQUIRED COMPONENTS {component})\n"
            f"add_executable({target} {target}.cpp)\n"
            f"target_compile_features({target} PRIVATE cxx_std_20)\n"
            f"target_link_libraries({target} PRIVATE caors::{component})\n"
            f"add_test(NAME {target} COMMAND {target})\n"
        )
    (output / "CMakeLists.txt").write_bytes(cmake.encode())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--examples", type=Path, help="向空目录提取独立 CMake 示例工程")
    args = parser.parse_args()
    files = subprocess.check_output([
        "git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "*.md"
    ]).decode().split("\0")
    errors = []
    presets, options = build_contract()
    pages = {}
    anchors = {}
    for name in files:
        path = Path(name)
        if not path.is_file() or name.startswith("vendor/"):
            continue
        content = path.read_text(encoding="utf-8-sig")
        if name == "README.md" or name.startswith("docs/"):
            errors.extend(check_build_examples(name, content, presets, options))
        prose = re.sub(r"^```[^\n]*\n.*?^```[ \t]*$", "", content, flags=re.M | re.S)
        pages[path.resolve()] = prose
        anchors[path.resolve()] = {slug(t) for t in re.findall(r"^#+ (.+)", prose, re.M)}
        anchors[path.resolve()].update(re.findall(r'(?:id|name)="([^"]+)"', prose))
        if name.startswith("docs/"):
            if re.search(r"^```", prose, re.M) or len(re.findall(r"^# ", prose, re.M)) != 1:
                errors.append(f"{name} 标题或代码围栏异常")
            if path.parent == Path("docs") and path.name not in ("README.md", "roadmap.md"):
                errors.append(f"{name} 请归入对应分类")
            for header in re.findall(r"[<`](caors/[\w./-]+\.h)[>`]", content):
                source = Path("include", header)
                if not source.is_file() and not source.with_suffix(".h.in").is_file():
                    errors.append(f"{name} 找不到公共头 {header}")
            if name.startswith(("docs/reference/", "docs/guides/")):
                if re.search(r"^#+ .*?(?:从旧|接口迁移|升级指南)|/docs/(?:records|plans)/", prose, re.M):
                    errors.append(f"{name} 请只保留当前用法")
                for token in re.findall(
                    r"\b(?:declared_type_guid|find_property_ptr|mutable_find_property_ptr|"
                    r"get_owner_type|parent_cast_ops|overload_sets)\b", content
                ):
                    errors.append(f"{name} 检查已撤销的接口 {token}")

    count = 0
    for page, prose in pages.items():
        for target in re.findall(r"\[[^\]\n]*\]\(([^)\n]+)\)", prose):
            if "://" in target or target.startswith(("mailto:", "<")):
                continue
            path, _, key = unquote(target).partition("#")
            dest = (page.parent / path).resolve() if path else page
            count += 1
            if not dest.exists() or (key and dest.suffix == ".md" and key not in anchors.get(dest, ())):
                errors.append(f"{page.relative_to(Path.cwd())} -> {target}")
        if page.is_relative_to(Path("docs").resolve()) and page.name != "README.md":
            if f"]({page.name})" not in pages.get(page.with_name("README.md"), ""):
                errors.append(f"{page.name} 未接入分类索引")
    print(f"检查 {len(pages)} 页、{count} 个本地链接，发现 {len(errors)} 个问题")
    for error in errors:
        print(error)
    if not errors and args.examples:
        prepare_examples(args.examples)
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
