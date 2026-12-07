# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""查询开放 PR 的最新提交是否已进入目标分支和临时集成分支。"""

import argparse
import subprocess
import sys
from urllib.parse import quote


def github(path, query, *, paginate=False):
    command = ["gh", "api", "--method", "GET"]
    if paginate:
        command.append("--paginate")
    command.extend([f"repos/{{owner}}/{{repo}}/{path}", "--jq", query])
    return subprocess.run(
        command, check=True, stdout=subprocess.PIPE, encoding="utf-8"
    ).stdout.strip()


def contains_commit(branch_tip, pr_head):
    if branch_tip == pr_head:
        return True
    status = github(f"compare/{branch_tip}...{pr_head}?per_page=1", ".status")
    if status not in {"ahead", "behind", "identical", "diverged"}:
        raise ValueError(f"GitHub 返回了未知的提交比较状态 {status!r}")
    return status in {"behind", "identical"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", default="main", help="PR 的目标分支，默认 main")
    parser.add_argument("--integration", help="同时检查此集成分支是否包含 PR 提交")
    args = parser.parse_args()

    refs = list(dict.fromkeys(ref for ref in (args.base, args.integration) if ref))
    tips = [github(f"commits/{quote(ref, safe='')}", ".sha") for ref in refs]
    rows = github(
        f"pulls?state=open&per_page=100&base={quote(args.base, safe='')}",
        '.[] | [.number, .head.ref, .head.sha] | @tsv',
        paginate=True,
    )
    for ref, tip in zip(refs, tips):
        print(f"{ref} @ {tip}")
    if not rows:
        print(f"没有以 {args.base} 为目标的开放 PR。")
        return

    print("\t".join(["PR", "来源分支", "PR HEAD", *(f"{ref} 包含此提交" for ref in refs)]))
    for row in rows.splitlines():
        number, source, head = row.split("\t")
        flags = ["是" if contains_commit(tip, head) else "否" for tip in tips]
        print("\t".join([f"#{number}", source, head[:12], *flags]))


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.CalledProcessError, ValueError) as error:
        sys.exit(f"查询未完成：{error}")
