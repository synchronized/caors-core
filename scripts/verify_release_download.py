# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""从 GitHub Release 重新下载附件，与发布前保存的 CAORS manifest 比对。"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def gh_json(*args):
    output = subprocess.check_output(["gh", *args], encoding="utf-8")
    return json.loads(output)


def expected_assets(manifest, manifest_digest):
    expected = {"release-manifest.json": manifest_digest}
    if not isinstance(manifest["artifacts"], list) or not manifest["artifacts"]:
        raise ValueError("manifest 缺少交付制品")
    for item in manifest["artifacts"]:
        name = item["archive"]
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", name):
            raise ValueError(f"制品名称无效：{name!r}")
        if name in expected or name == "SHA256SUMS":
            raise ValueError(f"制品名称重复或保留：{name}")
        if not re.fullmatch("[0-9a-f]{64}", item["sha256"]):
            raise ValueError(f"{name} 的 SHA-256 无效")
        expected[name] = item["sha256"]
    return expected


def verify_download(directory, expected, artifacts):
    actual_names = {entry.name for entry in directory.iterdir()}
    if actual_names != set(expected) | {"SHA256SUMS"}:
        raise ValueError("下载的文件集与发布前的 manifest 不一致")
    sums = {}
    for line in (directory / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-fA-F]{64}) [ *](.+)", line)
        if not match or match[2] in sums:
            raise ValueError("SHA256SUMS 含有无效或重复条目")
        sums[match[2]] = match[1].lower()
    if sums != expected:
        raise ValueError("公开校验清单与发布前保存的摘要不一致")
    for name, digest in expected.items():
        if sha256(directory / name) != digest:
            raise ValueError(f"{name} 下载后的 SHA-256 不符")
    for item in artifacts:
        if (directory / item["archive"]).stat().st_size != item["bytes"]:
            raise ValueError(f"{item['archive']} 下载后的字节数不符")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True, help="发布前验收留存的 manifest 路径")
    args = parser.parse_args()
    data = args.manifest.read_bytes()
    manifest = json.loads(data)
    tag = manifest["tag"]
    if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", tag) or tag != "v" + manifest["version"]:
        raise ValueError("manifest 的标签与工程版本不符")
    commit = manifest["commit"]
    if not re.fullmatch("[0-9a-f]{40}", commit) or type(manifest["prerelease"]) is not bool:
        raise ValueError("manifest 需要完整提交 SHA 和布尔型 prerelease")
    expected = expected_assets(manifest, hashlib.sha256(data).hexdigest())

    api = "repos/{owner}/{repo}/git"
    ref = gh_json("api", f"{api}/ref/tags/{tag}")["object"]
    if ref["type"] != "tag":
        raise ValueError(f"{tag} 应为带注释的发布标签")
    target = gh_json("api", f"{api}/tags/{ref['sha']}")["object"]
    if target["type"] != "commit" or target["sha"] != commit:
        raise ValueError(f"{tag} 指向的提交与验收提交不符")
    release = gh_json("release", "view", tag, "--json", "tagName,isDraft,isPrerelease,assets")
    if release["tagName"] != tag or release["isDraft"] or release["isPrerelease"] != manifest["prerelease"]:
        raise ValueError("Release 的标签、公开状态或预发布标记不符")
    if sorted(a["name"] for a in release["assets"]) != sorted([*expected, "SHA256SUMS"]):
        raise ValueError("Release 附件清单与预期不一致")
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["gh", "release", "download", tag, "--dir", tmp], check=True)
        verify_download(Path(tmp), expected, manifest["artifacts"])
    print(f"{tag} 下载复核通过，提交 {commit}，已核对 {len(expected) + 1} 个附件。")


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, TypeError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"发布下载复核失败：{error}")
