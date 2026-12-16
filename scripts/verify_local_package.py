# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""从本地 Git 提交复验 Windows MSVC 离线交付闭包。只写新验证目录，不发布。"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import zipfile

from verify_release_download import expected_assets, sha256, verify_download


def run(*args):
    subprocess.run(args, check=True)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def setting(path, name):
    text = path.read_text(encoding="utf-8")
    match = re.search(r'^\s*set\(' + name + r' "([^"]+)"\)', text, re.M)
    require(match, f"未找到配置 {name}")
    return match[1]


def write_zip(archive, root, files):
    with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as output:
        for path in sorted(files):
            require(path.is_file() and not path.is_symlink(), f"非普通文件 {path}")
            output.write(path, path.relative_to(root).as_posix())


def inspect_zip(archive, role):
    # 仅处理本次自行生成的归档。内部文件清单与外部归档摘要分离。
    files = {}
    with zipfile.ZipFile(archive) as source:
        for item in source.infolist():
            if item.is_dir():
                continue
            require(item.filename not in files, f"重复文件 {item.filename}")
            files[item.filename] = hashlib.sha256(source.read(item)).hexdigest()
    require(files, f"空归档 {archive.name}")
    return dict(archive=archive.name, bytes=archive.stat().st_size, sha256=sha256(archive),
                role=role, files=files)


def check_glm(source, cache):
    catalog = source / "cmake/caors_dependency_catalog.cmake"
    dep = {k.lower(): setting(catalog, "CAORS_GLM_" + k)
           for k in ("VERSION", "COMMIT", "SHA256", "LICENSE")}
    archive = cache / ("glm-" + dep["sha256"] + ".tar.gz")
    require(sha256(archive) == dep["sha256"], "GLM 归档摘要不符")
    with tarfile.open(archive) as bundle:
        notices = [m for m in bundle if m.isfile() and
                   re.match(r"^(copying|license|notice|copyright)(\.|$)", Path(m.name).name, re.I)]
        require(len(notices) == 1 and notices[0].name == "glm-" + dep["commit"] + "/copying.txt",
                "GLM 许可或 NOTICE 文件发生变化，请重新核对")
        license_text = bundle.extractfile(notices[0]).read()
    require(dep["license"] == "MIT" and b"The MIT License" in license_text and
            b"G-Truc Creation" in license_text, "GLM 许可原文不符合已核对的版本")
    dep["license_sha256"] = hashlib.sha256(license_text).hexdigest()
    return archive, dep


def check_sdk(sdk, source, dep, shared):
    license_file = sdk / "share/doc/caors/LICENSE"
    glm_license = sdk / "share/licenses/caors/glm/copying.txt"
    require(license_file.read_bytes() == (source / "LICENSE").read_bytes(), "项目许可不符")
    require(sha256(glm_license) == dep["license_sha256"], "GLM 许可不符")
    for relative in ("include/caors/version.h", "include/caors-deps/glm/glm.hpp",
                     "lib/caors.lib", "lib/cmake/caors/caorsConfig.cmake"):
        require((sdk / relative).is_file(), f"SDK 缺少 {relative}")
    dll = sdk / "bin/caors.dll"
    require(dll.is_file() == shared, "DLL 与链接配置不符")
    return [dll, license_file, glm_license] if shared else []


def verify(args):
    repository = Path(__file__).resolve().parents[1]
    git = ["git", "-C", repository]
    sha = subprocess.check_output([*git, "rev-parse", "--verify", "HEAD"], text=True).strip()
    require(not subprocess.check_output([*git, "status", "--porcelain", "--untracked-files=no"]),
            "请从没有已跟踪文件改动的检出运行，以固定脚本与源码身份")
    root = args.output.resolve()
    root.mkdir(parents=True, exist_ok=False)
    delivery = root / "artifacts"
    delivery.mkdir()
    source, build = root / "src", root / "producer"
    src_zip = delivery / "source.zip"
    run(*git, "archive", "--format=zip", "-o", src_zip, sha)
    with zipfile.ZipFile(src_zip) as archive:
        archive.extractall(source)
    version = setting(source / "cmake/caors_version.cmake", "CAORS_PROJECT_VERSION")
    glm, dep = check_glm(source, args.archives.resolve())
    bootstrap = source / "cmake/CaorsBuild.cmake"
    tools = {key.lower(): setting(bootstrap, "CAORS_BUILD_" + key)
             for key in ("COMMIT", "SHA256")}
    build_archive = glm.parent / ("caors-build-" + tools["sha256"] + ".tar.gz")
    require(sha256(build_archive) == tools["sha256"], "caors-build 归档摘要不符")
    offline = delivery / "offline.zip"
    write_zip(offline, glm.parent.parent, [glm, build_archive])
    with zipfile.ZipFile(offline) as archive:
        archive.extractall(root / "cache")
    shared = args.linkage == "SHARED"
    run("cmake", "-S", source, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        "-DCAORS_LIBRARY_TYPE=" + args.linkage, "-DCAORS_BUILD_TESTING=OFF",
        "-DCAORS_BUILD_EXAMPLES=OFF", "-DCAORS_DEPENDENCY_OFFLINE=ON",
        "-DCAORS_DEPENDENCY_SOURCE_CACHE_DIR:PATH=" + (root / "cache").as_posix())
    compiler, = (build / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake")
    require(setting(compiler, "CMAKE_CXX_COMPILER_ID") == "MSVC", "当前验证仅覆盖 MSVC")
    run("cmake", "--build", build)

    sdk, modules = root / "sdk", root / "modules"
    run("cmake", "--install", build, "--prefix", sdk)
    run("cmake", "--install", build, "--prefix", modules, "--component", "CaorsBuild")
    runtime = check_sdk(sdk, source, dep, shared)
    require((modules / "share/doc/caors/LICENSE").read_bytes() == (source / "LICENSE").read_bytes(),
            "独立构建模块许可与项目不一致")
    artifacts = [inspect_zip(src_zip, "source"), inspect_zip(offline, "offline")]
    if runtime:
        write_zip(delivery / "runtime.zip", sdk, runtime)
        artifacts.append(inspect_zip(delivery / "runtime.zip", "runtime"))

    for folder, project in ((modules, "cmake/build_consumer"), (sdk, "installed_package")):
        archive = delivery / (folder.name + ".zip")
        write_zip(archive, folder, (p for p in folder.rglob("*") if p.is_file()))
        artifacts.append(inspect_zip(archive, folder.name))
        moved = root / ("moved-" + folder.name)
        with zipfile.ZipFile(archive) as z:
            z.extractall(moved)
        # 移走原前缀，防止错误的绝对路径使消费者意外通过。
        folder.rename(root / ("unused-" + folder.name))
        consumer = root / ("check-" + folder.name)
        options = ["-DCMAKE_PREFIX_PATH:PATH=" + moved.as_posix(),
                   "-DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF",
                   "-DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF"]
        if folder == sdk:
            options += ["-DCMAKE_BUILD_TYPE=Release", "-DCAORS_INSTALLED_SHARED=" +
                        ("ON" if shared else "OFF"),
                        "-DCAORS_INSTALLED_RUNTIME_DIR:PATH=" + (moved / "bin").as_posix()]
        run("cmake", "-S", source / "tests" / project, "-B", consumer, "-G", "Ninja", *options)
        if folder == sdk:
            run("cmake", "--build", consumer)
            run("ctest", "--test-dir", consumer, "--output-on-failure", "--no-tests=error",
                "--timeout", "90")

    if runtime:
        # 仅复制宿主程序，在运行时包目录单独启动，不能依赖 SDK 中的链接库或头文件。
        target = root / "check-runtime"
        with zipfile.ZipFile(delivery / "runtime.zip") as z:
            z.extractall(target)
        for kind in ("consumer", "coroutine_consumer"):
            name = "caors_installed_" + kind + ".exe"
            shutil.copyfile(root / "check-sdk/consumer" / name, target / "bin" / name)
            subprocess.run([target / "bin" / name], cwd=target / "bin", timeout=90, check=True)

    components = set()
    for file in (root / "moved-sdk/lib/cmake/caors").glob("*Targets.cmake"):
        text = file.read_text(encoding="utf-8")
        components.update(re.findall(r"add_library\(caors::([a-zA-Z0-9_.-]+) ", text))
    require({"caors", "base", "math", "jobs"} <= components, "缺少必要的导出目标")
    manifest = dict(version=version, commit=sha, purpose="local-verification",
                    platform="Windows", arch=setting(compiler, "CMAKE_CXX_COMPILER_ARCHITECTURE_ID"),
                    toolchain="MSVC " + setting(compiler, "CMAKE_CXX_COMPILER_VERSION"),
                    abi="MSVC C++20", config="Release", linkage=args.linkage,
                    components=sorted(components),
                    dependencies={"glm": dep, "caors-build": tools}, artifacts=artifacts)
    path = delivery / "release-manifest.json"
    path.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    hashes = expected_assets(manifest, sha256(path))
    (delivery / "SHA256SUMS").write_text(
        "".join(f"{value}  {name}\n" for name, value in hashes.items()), encoding="ascii")
    verify_download(delivery, hashes, artifacts)
    print(sha, args.linkage, sha256(path))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archives", type=Path, required=True, help="归档缓存的 archives 目录")
    parser.add_argument("--output", type=Path, required=True, help="尚不存在的验证目录")
    parser.add_argument("--linkage", choices=("STATIC", "SHARED"), required=True)
    verify(parser.parse_args())
