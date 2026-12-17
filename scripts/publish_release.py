# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""复核源码预发布候选。默认只检查，快进与公开发布是独立操作。"""

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from prepare_release import check_archive, check_source, git, require
from verify_release_candidate import REPO, verify_runs
from verify_release_download import expected_assets, gh_json, sha256, verify_download


def stage(out, target, digest):
    # 将验收附件复制到私有临时目录再复核，避免验证后误用另一次构建。
    manifest = target / "release-manifest.json"
    shutil.copyfile(out / manifest.name, manifest)
    require(sha256(manifest) == digest, "与准备 PR 留存的 manifest 摘要不符")
    data = json.loads(manifest.read_bytes())
    version, commit = data["version"], data["commit"]
    check_source(version, commit)
    require(data["delivery"] == "source-only" and data["prerelease"] is True
            and data["tag"] == "v" + version, "仅支持源码预发布")
    expected = expected_assets(data, digest)
    archive = f"caors-{version}.tar.gz"
    require(set(expected) == {manifest.name, archive}, "归档名称不符")
    for name in (archive, "SHA256SUMS"):
        shutil.copyfile(out / name, target / name)
    verify_download(target, expected, data["artifacts"])
    check_archive(target / archive, version, commit)
    runs = data["verification"]
    require(verify_runs(commit, [item["id"] for item in runs.values()]) == runs,
            "工作流证据发生变化，请重新核对")
    return data


def remote(ref):
    lines = git("ls-remote", "origin", ref).splitlines()
    return dict(reversed(line.split("\t")) for line in lines).get(ref)


def fast_forward(base, commit, branch):
    require(remote("refs/heads/main") == base and remote("refs/heads/" + branch) == commit,
            "主线或候选已移动")
    git("merge-base", "--is-ancestor", base, commit)
    # 不使用 force 或管理员合并。服务端仍会拒绝并发产生的非快进更新。
    git("push", "--no-follow-tags", "origin", commit + ":refs/heads/main")
    require(remote("refs/heads/main") == commit, "请核实远端快进结果")


def check_pr(data, number, base):
    fields = ("state,headRefOid,headRefName,isCrossRepository,baseRefName,baseRefOid,"
              "mergeCommit,isDraft,mergeStateStatus,reviewDecision,statusCheckRollup")
    pr = gh_json("pr", "view", str(number), "--repo", REPO, "--json", fields)
    branch = "release/" + data["version"]
    commit = data["commit"]
    require(pr["headRefName"] == branch and not pr["isCrossRepository"]
            and pr["baseRefName"] == "main", "准备 PR 来源或目标不符")
    if base is not None:
        require(base and base != commit, "需要不同于候选的完整主线 SHA")
        require(pr["state"] == "OPEN" and not pr["isDraft"] and pr["headRefOid"] == commit
                and pr["baseRefOid"] == base and pr["mergeStateStatus"] == "CLEAN"
                and pr["reviewDecision"] in ("", None, "APPROVED"), "PR 不满足快进条件")
        require(all((item.get("conclusion") or item.get("state")) == "SUCCESS"
                    for item in pr["statusCheckRollup"]), "PR 存在未通过的检查")
        require(gh_json("api", f"repos/{REPO}/branches/main")["protected"] is False,
                "主线受保护，改用正常 PR 流程及合并后验收")
        fast_forward(base, commit, branch)
    else:
        require(pr["state"] == "MERGED" and pr["mergeCommit"]["oid"] == commit,
                "准备 PR 的合并提交与验收提交不符")
        main = remote("refs/heads/main")
        require(main, "无法取得主线")
        git("merge-base", "--is-ancestor", commit, main)


def publish(data, target, notes):
    tag, commit = data["tag"], data["commit"]
    require(notes.read_text(encoding="utf-8").strip(), "缺少发布说明")
    git("tag", "-a", tag, commit, "-m", "CAORS " + tag)
    ref = "refs/tags/" + tag
    git("push", "--no-follow-tags", "origin", ref)
    require(remote(ref + "^{}") == commit, "标签解引用失败，停止发布")
    subprocess.run(["gh", "release", "create", tag, "--repo", REPO, "--verify-tag",
                    "--prerelease", "--title", "CAORS " + tag, "--notes-file", str(notes),
                    *map(str, sorted(target.iterdir()))], check=True)
    subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("verify_release_download.py")),
                    "--manifest", str(target / "release-manifest.json")], check=True)


def execute(args):
    urls = {f"git@github.com:{REPO}.git", f"https://github.com/{REPO}.git",
            f"https://github.com/{REPO}"}
    require(git("remote", "get-url", "origin") in urls
            and git("remote", "get-url", "--push", "--all", "origin") in urls
            and gh_json("repo", "view", "--json", "nameWithOwner")["nameWithOwner"] == REPO,
            "请核实 origin 和 GitHub CLI 默认仓库")
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp)
        data = stage(args.out, target, args.manifest_sha256)
        tag = data["tag"]
        require(not remote("refs/tags/" + tag) and not git("tag", "--list", tag),
                "标签已存在，先核实实际状态，禁止覆盖")
        if args.publish is not None:
            require(args.publish == tag and args.notes, "需明确授权版本并提供发布说明")
        check_pr(data, args.pr, args.fast_forward)
        if args.publish is not None:
            publish(data, target, args.notes)
        elif args.fast_forward is not None:
            print("快进已核对，请确认准备 PR 合并状态。尚未发布。")
        else:
            print("主线提交和候选附件复核通过，未发布。")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--manifest-sha256", required=True)
    parser.add_argument("--pr", type=int, required=True)
    parser.add_argument("--notes", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--fast-forward", metavar="BASE_SHA")
    mode.add_argument("--publish", metavar="vX.Y.Z")
    execute(parser.parse_args())
