# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""在干净的验收工作树冻结 CAORS 源码包。不会修改版本、分支或远端。"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tarfile

from verify_release_download import sha256


def require(condition, message):
    if not condition:
        raise ValueError(message)


def git(*args):
    return subprocess.check_output(["git", *args], encoding="utf-8").strip()


def check_source(version, commit):
    require(re.fullmatch(r"\d+\.\d+\.\d+", version, re.ASCII), "需要 X.Y.Z 版本号")
    require(re.fullmatch("[a-f0-9]{40}", commit) and git("rev-parse", "HEAD") == commit,
            "HEAD 与验收 SHA 不符")
    require(not git("rev-parse", "--show-prefix") and not git("status", "--porcelain"),
            "请在干净的验收工作树根目录执行")
    source = git("show", commit + ":cmake/caors_version.cmake")
    require(re.findall(r'^set\(CAORS_PROJECT_VERSION "([^"]+)"\)$', source, re.M) == [version],
            "工程版本不符")


def check_archive(asset, version, commit):
    prefix = f"caors-{version}/"
    expected = {}
    listing = subprocess.check_output(["git", "ls-tree", "-rz", commit])
    for entry in listing.split(b"\0")[:-1]:
        meta, name = entry.split(b"\t", 1)
        mode, kind, oid = meta.split()
        require(kind == b"blob" and mode in (b"100644", b"100755"), "只支持普通源码文件")
        expected[prefix + name.decode()] = (oid.decode(), mode == b"100755")
    count = len(expected)
    with tarfile.open(asset, "r:gz") as archive:
        require(archive.pax_headers.get("comment") == commit, "归档提交不符")
        for item in archive:
            if item.isdir():
                require(item.name.split("/")[0] == prefix[:-1] and ".." not in item.name.split("/"),
                        "归档目录越界")
                continue
            require(item.isfile() and item.name in expected, f"异常或重复文件 {item.name}")
            data = archive.extractfile(item).read()
            # Git blob 身份包含对象头和长度，另用 SHA-256 锁定交付字节。
            oid = hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()
            require(expected.pop(item.name) == (oid, bool(item.mode & 0o100)), item.name)
    require(not expected, "归档缺少文件")
    return count


def prepare(version, commit, out):
    check_source(version, commit)
    out.mkdir(parents=True, exist_ok=False)
    asset = out / f"caors-{version}.tar.gz"
    git("archive", "--format=tar.gz", f"--prefix=caors-{version}/", "-o", str(asset), commit)
    count = check_archive(asset, version, commit)
    record = dict(version=version, commit=commit, sha256=sha256(asset), files=count)
    (out / "candidate.json").write_bytes((json.dumps(record, indent=2) + "\n").encode())
    print(asset, record)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    prepare(args.version, args.commit, args.out)
