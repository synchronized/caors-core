# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""兼容性实验使用的原生工具链选择器。仅在明确允许时安装。"""

import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

# 与 Microsoft WinGet LLVM.LLVM 的 x64 安装包摘要一致。
LLVM = {
    "18.1.8": "94af030060d88cc17e9f00ef1663ebdc1126b35e16bebdfa1e807984b70abd8f",
    "19.1.7": "f19ae5bc4823ac69ec01dc2ded503ec80a04ad2208dda1595d1f0413c148ef90",
    "20.1.8": "3197846a2b19063687dd56e93e34cd941e3548d907f23a6131571321bdf9fe7b",
}
MSVC = {"14.30": "17.0", "14.38": "17.8", "14.41": "17.11", "14.44": "17.14"}


def numbers(version):
    if not re.fullmatch(r"[0-9]+(?:\.[0-9]+){0,2}", version):
        raise ValueError(f"无效版本 {version!r}")
    return tuple(map(int, version.split(".")))


def matches(actual, wanted, minimum):
    value = numbers(actual)
    exact = numbers(wanted) if wanted else ()
    floor = numbers(minimum) if minimum else ()
    return value[:len(exact)] == exact and (value + (0, 0))[:3] >= (floor + (0, 0, 0))[:3]


def emit(key, value):
    if "\n" in str(value) or "\r" in str(value):
        raise ValueError(key)
    with open(os.environ[key], "a", encoding="utf-8") as stream:
        print(value, file=stream)


def output(*args):
    return subprocess.check_output(args, text=True, errors="replace").strip()


def msvc(wanted, minimum, install):
    installer = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer"
    vs = Path(output(installer / "vswhere.exe", "-latest", "-products", "*", "-requires",
                     "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"))

    def candidates():
        return sorted((p.name for p in (vs / "VC/Tools/MSVC").iterdir()
                       if (p / "bin/Hostx64/x64/cl.exe").is_file() and matches(p.name, wanted, minimum)),
                      key=numbers)

    versions = candidates()
    source = "preinstalled"
    if not versions and install:
        series = wanted or minimum
        component = f"Microsoft.VisualStudio.Component.VC.{series}.{MSVC[series]}.x86.x64"
        code = subprocess.call([installer / "setup.exe", "modify", "--installPath", vs,
                                "--add", component, "--quiet", "--norestart"])
        if code not in (0, 3010):
            raise RuntimeError(f"安装 {component} 失败，退出码 {code}")
        versions = candidates()
        source = "installer"
    if not versions:
        raise RuntimeError("未找到符合条件的 MSVC x64 工具集")
    series = ".".join(versions[-1].split(".")[:2])
    dev = vs / "Common7/Tools/VsDevCmd.bat"
    command = f'call "{dev}" -no_logo -arch=x64 -host_arch=x64 -vcvars_ver={series} >nul && set'
    # 只传递构建需要的环境，避免把 CI 令牌写入环境文件。
    env = {}
    for line in subprocess.check_output(command, shell=True, text=True, errors="replace").splitlines():
        key, _, value = line.partition("=")
        if re.fullmatch(r"PATH|INCLUDE|LIB|LIBPATH|VC.*|VS.*|WindowsSdk.*|UniversalCRTSdkDir|"
                        r"UCRTVersion|ExtensionSdkDir|Framework.*|NETFXSDKDir", key, re.I):
            env[key.upper()] = value
    actual = env["VCTOOLSVERSION"].rstrip("\\")
    compiler = Path(env["VCTOOLSINSTALLDIR"]) / "bin/Hostx64/x64/cl.exe"
    if not matches(actual, wanted, minimum) or not compiler.is_file():
        raise RuntimeError(f"实际加载的 MSVC 工具集不符 {actual}")
    for key, value in env.items():
        emit("GITHUB_ENV", f"{key}={value}")
    return actual, compiler, compiler, source


def detect(kind, cc, cxx):
    if not cc or not cxx or not Path(cc).is_file() or not Path(cxx).is_file():
        return None
    if kind == "gcc":
        version = output(cxx, "-dumpfullversion")
    else:
        version = re.search(r"clang version ([0-9.]+)", output(cxx, "--version"))[1]
    return version, Path(cc), Path(cxx)


def find(kind, wanted, minimum):
    candidates = []
    if os.name == "nt":
        if kind != "llvm":
            raise ValueError("GCC Action 仅支持 Linux")
        paths = [shutil.which("clang-cl"), Path(os.environ["ProgramFiles"]) / "LLVM/bin/clang-cl.exe"]
        for path in paths:
            candidates.append(detect(kind, path, path))
    else:
        cc, cxx = ("gcc", "g++") if kind == "gcc" else ("clang", "clang++")
        for suffix in ["", *[f"-{v}" for v in range(12, 31)]]:
            candidates.append(detect(kind, shutil.which(cc + suffix), shutil.which(cxx + suffix)))
    return max((item for item in candidates if item and matches(item[0], wanted, minimum)),
               key=lambda item: numbers(item[0]), default=None)


def install_llvm(wanted, minimum):
    version = max((v for v in LLVM if matches(v, wanted, minimum)), key=numbers)
    dest = Path(tempfile.mkdtemp(dir=os.environ["RUNNER_TEMP"]))
    archive = dest / f"LLVM-{version}-win64.exe"
    url = f"https://github.com/llvm/llvm-project/releases/download/llvmorg-{version}/{archive.name}"
    subprocess.run(["curl.exe", "-fLsS", "--retry", "3", "-o", archive, url], check=True)
    with archive.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != LLVM[version]:
            raise ValueError("LLVM 归档摘要错误")
    subprocess.run(["7z", "x", "-y", f"-o{dest}", archive], check=True, stdout=subprocess.DEVNULL)
    compiler = dest / "bin/clang-cl.exe"
    return detect("llvm", compiler, compiler)


def add_llvm_repository(major, sudo):
    # 仅为 Ubuntu 24.04 实验补充缺失的 LLVM 系列，不向全局信任库添加密钥。
    if major not in (18, 19, 20) or 'VERSION_CODENAME=noble' not in Path("/etc/os-release").read_text():
        return
    key = Path(os.environ["RUNNER_TEMP"]) / "llvm.asc"
    subprocess.run(["curl", "-fsSL", "--retry", "3", "-o", key,
                    "https://apt.llvm.org/llvm-snapshot.gpg.key"], check=True)
    listing = output("gpg", "--show-keys", "--with-colons", key)
    fingerprint = "6084F3CF814B57C1CF12EFD515CF4D18AF4F7421"
    if f"fpr:::::::::{fingerprint}:" not in listing or listing.count("pub:") != 1:
        raise ValueError("LLVM 软件源签名密钥不符")
    dest = "/etc/apt/keyrings/caors-llvm.asc"
    subprocess.run([*sudo, "install", "-Dm644", key, dest], check=True)
    entry = f"deb [signed-by={dest}] https://apt.llvm.org/noble/ llvm-toolchain-noble-{major} main\n"
    subprocess.run([*sudo, "tee", "/etc/apt/sources.list.d/caors-llvm.list"],
                   input=entry, text=True, check=True)


def setup(kind):
    wanted, minimum = os.environ["VERSION"], os.environ["MINIMUM"]
    install = os.environ["INSTALL"] == "true"
    matches("0.0.0", wanted, minimum)
    if kind == "msvc":
        actual, cc, cxx, source = msvc(wanted, minimum, install)
    else:
        found = find(kind, wanted, minimum)
        source = "preinstalled"
        if not found and install:
            if os.name == "nt":
                found = install_llvm(wanted, minimum)
                source = "llvm.org"
            else:
                if not (wanted or minimum):
                    raise ValueError("安装工具链需要版本或最低版本")
                major = numbers(wanted or minimum)[0]
                packages = ([f"gcc-{major}", f"g++-{major}"] if kind == "gcc"
                            else [f"clang-{major}", f"libclang-rt-{major}-dev"])
                sudo = [] if os.getuid() == 0 else ["sudo"]
                if kind == "llvm" and not output("apt-cache", "showpkg", packages[0]).strip():
                    add_llvm_repository(major, sudo)
                subprocess.run([*sudo, "apt-get", "update"], check=True)
                subprocess.run([*sudo, "apt-get", "install", "-y", *packages], check=True)
                found = find(kind, wanted, minimum)
                source = "apt"
        if not found or not matches(found[0], wanted, minimum):
            raise RuntimeError(f"未找到符合条件的 {kind} {wanted} 最低版本 {minimum}")
        actual, cc, cxx = found
    print(kind, actual, cxx, source)
    for key, value in (("version", actual), ("path", cxx), ("source", source)):
        emit("GITHUB_OUTPUT", f"{key}={value}")
    emit("GITHUB_PATH", cxx.parent)
    emit("GITHUB_ENV", f"CC={cc}")
    emit("GITHUB_ENV", f"CXX={cxx}")
    emit("GITHUB_STEP_SUMMARY", f"- {kind} {actual} ({source}) `{cxx}`")
