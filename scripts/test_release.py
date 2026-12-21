# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

"""在临时 Git 仓库中演练发布。GitHub 请求、发布与下载使用替身。"""

from contextlib import chdir
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from prepare_release import git, prepare
import publish_release as release
import verify_release_candidate as candidate
from verify_release_download import sha256, verify_download

VERSION = "1.2.3"
BRANCH = "release/" + VERSION


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(chdir(root))
        git("init", "-q", "--bare", "-b", "main", "remote.git")
        git("init", "-q", "-b", "main", "work")
        self.enterContext(chdir(root / "work"))
        git("config", "user.name", "Release test")
        git("config", "user.email", "test@example.invalid")
        git("config", "commit.gpgsign", "false")
        git("config", "tag.gpgsign", "false")
        git("remote", "add", "origin", str(root / "remote.git"))
        self.base = self.commit("base")
        git("push", "-q", "origin", "main")
        git("switch", "-q", "-c", BRANCH)
        Path("cmake").mkdir()
        Path("cmake/caors_version.cmake").write_bytes(b'set(CAORS_PROJECT_VERSION "1.2.3")\n')
        self.sha = self.commit("candidate")
        git("push", "-q", "origin", BRANCH)
        self.out = root / "out"
        self.target = root / "target"
        self.target.mkdir()
        self.pr = dict(headRefName=BRANCH, baseRefName="main", headRefOid=self.sha,
                       baseRefOid=self.base, state="OPEN", mergeStateStatus="CLEAN",
                       reviewDecision="APPROVED", isDraft=False, isCrossRepository=False,
                       statusCheckRollup=[])

    def commit(self, name):
        git("add", ".")
        git("commit", "-qm", name, "--allow-empty")
        return git("rev-parse", "HEAD")

    def api(self, command, url):
        self.assertEqual(command, "api")
        rid = int(url.split("/runs/")[1].split("/")[0])
        name = list(candidate.WORKFLOWS)[rid - 1]
        if "/jobs" in url:
            jobs = [dict(name=n, conclusion="success", head_sha=self.sha)
                    for n in candidate.WORKFLOWS[name]]
            return dict(total_count=len(jobs), jobs=jobs)
        return dict(head_sha=self.sha, event="workflow_dispatch", run_attempt=1,
                    path=f".github/workflows/{name}.yml", status="completed",
                    conclusion="success", html_url=url)

    def verified(self):
        prepare(VERSION, self.sha, self.out)
        self.enterContext(patch.object(candidate, "gh_json", self.api))
        with patch.object(candidate, "validate_source", return_value={}), patch.object(candidate, "run"):
            candidate.verify(self.out, range(1, 5), 2)
        return sha256(self.out / "release-manifest.json")

    def test_roundtrip(self):
        data = release.stage(self.out, self.target, self.verified())
        with patch.object(release, "gh_json", side_effect=[self.pr, {"protected": False}]):
            release.check_pr(data, 1, self.base)
        self.assertEqual(release.remote("refs/heads/main"), self.sha)
        self.pr.update(state="MERGED", mergeCommit={"oid": self.sha})
        with patch.object(release, "gh_json", return_value=self.pr):
            release.check_pr(data, 1, None)
        notes = self.out / "notes.md"
        notes.write_bytes(b"test")
        calls = []
        original = subprocess.run

        def simulate(args, **kwargs):
            if args[0] == "git":
                return original(args, **kwargs)
            calls.append(args)

        with patch.object(subprocess, "run", simulate):
            release.publish(data, self.target, notes)
        self.assertEqual(release.remote("refs/tags/v1.2.3^{}"), self.sha)
        self.assertEqual(calls[0][:3], ["gh", "release", "create"])
        self.assertIn("--verify-tag", calls[0])
        self.assertIn("--prerelease", calls[0])
        self.assertEqual(Path(calls[1][2]).name, "verify_release_download.py")
        with patch.object(subprocess, "run", simulate), self.assertRaises(subprocess.CalledProcessError):
            release.publish(data, self.target, notes)
        self.assertEqual(len(calls), 2)

    def test_stale_refs_and_divergence(self):
        other = self.commit("changed")
        git("push", "-q", "origin", BRANCH)
        with self.assertRaises(ValueError):
            release.fast_forward(self.base, self.sha, BRANCH)
        git("switch", "-q", "main")
        main = self.commit("parallel")
        git("push", "-q", "origin", "main")
        with self.assertRaises(ValueError):
            release.fast_forward(self.base, other, BRANCH)
        with self.assertRaises(subprocess.CalledProcessError):
            release.fast_forward(main, other, BRANCH)
        self.assertEqual(release.remote("refs/heads/main"), main)

    def test_protection_and_failed_checks(self):
        data = dict(version=VERSION, commit=self.sha)
        with patch.object(release, "gh_json", side_effect=[self.pr, {"protected": True}]):
            with self.assertRaises(ValueError):
                release.check_pr(data, 1, self.base)
        self.pr["statusCheckRollup"] = [{"conclusion": "FAILURE"}]
        with patch.object(release, "gh_json", return_value=self.pr), self.assertRaises(ValueError):
            release.check_pr(data, 1, self.base)
        self.assertEqual(release.remote("refs/heads/main"), self.base)

    def test_merge_requires_new_sha(self):
        git("switch", "-q", "main")
        git("merge", "--no-ff", "-qm", "merge", BRANCH)
        merged = git("rev-parse", "HEAD")
        git("push", "-q", "origin", "main")
        self.pr.update(state="MERGED", mergeCommit={"oid": merged})
        with patch.object(release, "gh_json", return_value=self.pr):
            with self.assertRaises(ValueError):
                release.check_pr(dict(version=VERSION, commit=self.sha), 1, None)
            release.check_pr(dict(version=VERSION, commit=merged), 1, None)

    def test_unified_release(self):
        run = self.api("api", "test/runs/1")
        run["path"] = ".github/workflows/ci.yml"
        jobs = []
        for i, name in enumerate(candidate.WORKFLOWS, 1):
            for job in self.api("api", f"test/runs/{i}/jobs")["jobs"]:
                jobs.append(dict(job, name=name + " / " + job["name"]))
        self.assertEqual(len(jobs), 17)

        def verify(rows):
            with patch.object(candidate, "gh_json", side_effect=[run, dict(total_count=len(rows), jobs=rows)]):
                return candidate.verify_runs(self.sha, [5])

        self.assertEqual(verify(jobs)["ci"]["id"], 5)
        cached = [dict(job, name=job["name"] + " (sccache)") if job["name"].startswith("windows / ")
                  else job for job in jobs]
        with self.assertRaisesRegex(ValueError, "验收作业"):
            verify(cached)
        for rows in (jobs[:-1], jobs + jobs[:1], [dict(jobs[0], conclusion="skipped"), *jobs[1:]],
                     [dict(jobs[0], head_sha=self.base), *jobs[1:]]):
            with self.assertRaises(ValueError):
                verify(rows)
        run["event"] = "schedule"
        with self.assertRaises(ValueError):
            verify(jobs)

    def test_failed_or_incomplete_workflows(self):
        with patch.object(candidate, "gh_json", self.api):
            for sha, ids in [(self.base, range(1, 5)), (self.sha, [1, 2, 3, 3]), (self.sha, [1])]:
                with self.assertRaises(ValueError):
                    candidate.verify_runs(sha, ids)
        for change in ({"conclusion": "skipped"}, {"name": "unexpected"}, {"head_sha": self.base}):
            jobs = self.api("api", "test/runs/1/jobs")
            jobs["jobs"][0].update(change)
            with patch.object(candidate, "gh_json", side_effect=[self.api("api", "test/runs/1"), jobs]):
                with self.assertRaises(ValueError):
                    candidate.verify_runs(self.sha, range(1, 5))

    def test_tampered_bundle(self):
        digest = self.verified()
        for name in ("caors-1.2.3.tar.gz", "release-manifest.json", "SHA256SUMS"):
            path = self.out / name
            original = path.read_bytes()
            path.write_bytes(original + b"bad")
            with self.assertRaises(ValueError):
                release.stage(self.out, self.target, digest)
            path.write_bytes(original)
        with self.assertRaises(ValueError):
            release.stage(self.out, self.target, "0" * 64)

    def test_download_rejects_extra_files(self):
        digest = self.verified()
        data = json.loads((self.out / "release-manifest.json").read_bytes())
        with self.assertRaises(ValueError):
            verify_download(self.out, release.expected_assets(data, digest), data["artifacts"])

    def test_wrong_version_and_dirty_tree(self):
        with self.assertRaises(ValueError):
            prepare("1.2.4", self.sha, self.out)
        Path("new.txt").touch()
        with self.assertRaises(ValueError):
            prepare(VERSION, self.sha, self.out)


if __name__ == "__main__":
    unittest.main()
