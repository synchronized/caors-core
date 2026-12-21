# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""核验固定提交的 GitHub Actions 和源码包，生成源码预发布清单。"""

import argparse
import json
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

from prepare_release import check_archive, check_source, require
from verify_release_download import gh_json, sha256

REPO = "synchronized/caors-core"
WORKFLOWS = {
    "linux": {
        "linux-gcc-release", "linux-clang-release", "linux-gcc-static-release",
        "linux-clang-static-release", "linux-clang-asan", "linux-clang-ubsan",
        "Tracy SHARED BASIC", "Tracy STATIC DETAILED",
        "GCC 静态 Debug 无异常与 C/C++ 链接", "Android arm64 交叉编译与链接",
    },
    "windows": {
        "windows-msvc-release", "windows-msvc-static-release",
        "windows-clang-cl-release", "windows-clang-cl-static-release",
    },
    "emscripten": {"web"},
    "linux-stress": {"Shared · Clang TSan 并发契约", "Shared · Clang ASan Stress"},
}


def verify_runs(commit, ids):
    require(len(ids) in (1, len(WORKFLOWS)), "需要一个统一验收 ID 或全部平台的 ID")
    expected = WORKFLOWS
    if len(ids) == 1:
        expected = {"ci": {f"{platform} / {job}" for platform, jobs in WORKFLOWS.items()
                           for job in jobs}}
    checks = {}
    for rid in ids:
        require(type(rid) is int and rid > 0, "无效工作流 ID")
        url = f"repos/{REPO}/actions/runs/{rid}"
        run = gh_json("api", url)
        name = Path(run["path"]).stem
        require(name in expected and name not in checks and
                run["path"] == f".github/workflows/{name}.yml", "工作流重复或不符")
        require(run["head_sha"] == commit and run["event"] == "workflow_dispatch" and
                run["status"] == "completed" and run["conclusion"] == "success",
                f"工作流 {rid} 的 SHA、事件或结果不符")
        jobs = gh_json("api", url + "/jobs?per_page=100")
        names = sorted(job["name"] for job in jobs["jobs"])
        require(jobs["total_count"] == len(names) and names == sorted(expected[name]) and
                all(job["conclusion"] == "success" and job["head_sha"] == commit
                    for job in jobs["jobs"]), f"{name} 验收作业不完整或未通过")
        checks[name] = dict(id=rid, attempt=run["run_attempt"], url=run["html_url"],
                            commit=commit, jobs=names)
    require(checks.keys() == expected.keys(), "缺少必需工作流")
    return checks


def run(*args):
    subprocess.run(list(map(str, args)), check=True)


def validate_source(asset, version, base, jobs):
    common = ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCAORS_LIBRARY_TYPE=STATIC",
              "-DCAORS_BUILD_TESTING=ON", "-DBUILD_TESTING=ON", "-DCAORS_BUILD_BENCHMARKS=ON",
              "-DCAORS_BUILD_EXAMPLES=OFF", "-DCAORS_BUILD_EXAMPLE_TESTING=OFF"]
    for mode in ("online", "offline"):
        with tarfile.open(asset, "r:gz") as archive:
            archive.extractall(base / mode, filter="data")
        source = base / mode / f"caors-{version}"
        cache = base / ("cache-" + mode)
        if mode == "offline":
            # 只复制归档，禁止复用已展开的第三方源或构建目录。
            archives = cache / "archives"
            shutil.copytree(base / "cache-online/archives", archives)
            locked = set()
            for file in ("caors_dependency_catalog.cmake", "CaorsBuild.cmake"):
                text = (source / "cmake" / file).read_text(encoding="utf-8")
                locked.update(re.findall(r'set\(CAORS_\w+_SHA256 "([a-f0-9]{64})"\)', text))
            actual = {sha256(f) for f in archives.rglob("*") if f.is_file() and f.stat().st_size}
            require(locked and actual == locked, "依赖缓存与锁定摘要不一致")
        build = base / ("build-" + mode)
        profile = base / ("profile-" + mode)
        options = [*common, "-DCAORS_BUILD_CACHE_DIR=" + cache.as_posix(),
                   "-DCAORS_BUILD_OFFLINE=" + ("ON" if mode == "offline" else "OFF")]
        run("cmake", "-S", source, "-B", build, *options)
        run("cmake", "-S", source, "-B", profile, *options,
            "-DCAORS_PROFILING_BACKEND=TRACY", "-DCAORS_PROFILING_LEVEL=DETAILED")

    test = ["--output-on-failure", "--no-tests=error", "--timeout", "120"]
    run("cmake", "--build", profile, "--parallel", jobs, "--target", "caors_profile_probe")
    run("ctest", "--test-dir", profile, *test, "-R", "^profiling[.]probe$")
    run("cmake", "--build", build, "--parallel", jobs, "--target", "caors_version_test",
        "caors_diagnostics_logger_test", "caors_async_runtime_test", "caors_math_basic_test",
        "caors_no_exceptions_test", "caors_foundation_benchmarks", "caors_profile_probe",
        "caors_profile_host", "caors_profile_runtime")
    run("ctest", "--test-dir", build, *test, "-R", "^caors[.]version$")
    run("ctest", "--test-dir", build, *test, "-R",
        "^profiling[.]|^caors[.](diagnostics[.]logger|async[.]runtime|math[.]basic|no_exceptions[.].*)$")
    install = base / "install"
    run("cmake", "--install", build, "--prefix", install)
    header = (install / "include/caors/version.h").read_text(encoding="utf-8")
    config = list(install.rglob("caorsConfigVersion.cmake"))
    require(f'k_version_string = "{version}"' in header and len(config) == 1 and
            f'set(PACKAGE_VERSION "{version}")' in config[0].read_text(encoding="utf-8"),
            "安装版本与候选不符")
    consumer = base / "consumer"
    run("cmake", "-S", source / "tests/installed_package", "-B", consumer,
        "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-Dcaors_DIR=" + config[0].parent.as_posix(),
        "-DCMAKE_PREFIX_PATH=" + install.as_posix(), "-DCAORS_EXPECTED_PREFIX=" + install.as_posix())
    run("cmake", "--build", consumer, "--parallel", jobs)
    run("ctest", "--test-dir", consumer, *test)
    compiler = next((build / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake")).read_text(encoding="utf-8")
    return dict(platform=platform.platform(), configuration="Ninja Release static",
                compiler=dict(re.findall(r'set\(CMAKE_CXX_COMPILER_(ID|VERSION) "([^"]+)"', compiler)),
                online_cold=True, offline_archives=len(locked), installed_package_version=version)


def verify(out, ids, jobs):
    candidate = json.loads((out / "candidate.json").read_bytes())
    version, commit = candidate["version"], candidate["commit"]
    check_source(version, commit)
    manifest = out / "release-manifest.json"
    sums = out / "SHA256SUMS"
    require(not manifest.exists() and not sums.exists() and jobs > 0, "输出已存在或并发度无效")
    asset = out / f"caors-{version}.tar.gz"
    digest = candidate["sha256"]
    require(sha256(asset) == digest, "源码包摘要不符")
    count = check_archive(asset, version, commit)
    checks = verify_runs(commit, ids)
    run(sys.executable, "-B", "-X", "utf8", "scripts/check_docs.py")
    with tempfile.TemporaryDirectory() as tmp:
        evidence = validate_source(asset, version, Path(tmp), jobs)
    require(sha256(asset) == digest, "验收期间源码包变化")
    item = dict(archive=asset.name, bytes=asset.stat().st_size, sha256=digest, files=count)
    data = dict(version=version, tag="v" + version, commit=commit, prerelease=True,
                delivery="source-only", artifacts=[item], verification=checks,
                archive_validation=evidence)
    manifest.write_bytes((json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode())
    sums.write_bytes(f"{digest}  {asset.name}\n{sha256(manifest)}  {manifest.name}\n".encode())
    print("验收清单 SHA-256", sha256(manifest))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--runs", type=int, nargs="+", required=True)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    verify(args.out.resolve(), args.runs, args.jobs)
