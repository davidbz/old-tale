"""Tests for milestone_stats.py: run by tools/lint/py_lint.sh."""

from __future__ import annotations

import contextlib
import io
import json
import tempfile
import unittest
from datetime import UTC, datetime
from pathlib import Path

from milestone_stats import Job, Run, StatsError, assign_runs, classify, main, parse_pr


def at(hour: int, minute: int = 0) -> datetime:
    return datetime(2026, 12, 6, hour, minute, tzinfo=UTC)


def stamp(hour: int, minute: int = 0) -> str:
    return f"2026-12-06T{hour:02}:{minute:02}:00Z"


def pr_json(
    number: int, branch: str, opened: int, merged: int, **extra: object
) -> dict[str, object]:
    data: dict[str, object] = {
        "number": number,
        "title": f"chore: PR {number}",
        "headRefName": branch,
        "createdAt": stamp(opened),
        "mergedAt": stamp(merged),
        "labels": [],
        "comments": [],
        "reviews": [],
        "commits": [{"committedDate": stamp(opened)}],
        "files": [{"path": "src/a.c", "additions": 10, "deletions": 2}],
    }
    data.update(extra)
    return data


def job(name: str, *failed_steps: str) -> dict[str, object]:
    return {
        "name": name,
        "run_attempt": 1,
        "conclusion": "failure" if failed_steps else "success",
        "steps": [{"name": s, "conclusion": "failure"} for s in failed_steps],
    }


class ParsePrTest(unittest.TestCase):
    def test_generated_files_are_not_changed_lines(self) -> None:
        files = [
            {"path": "src/a.c", "additions": 10, "deletions": 2},
            {"path": "third_party/licenses/SDL3.txt", "additions": 900, "deletions": 0},
        ]
        self.assertEqual(parse_pr(pr_json(1, "b", 9, 10, files=files), 0).changed_lines, 12)

    def test_comments_count_every_kind_and_the_first_review_is_kept(self) -> None:
        data = pr_json(
            1,
            "b",
            9,
            12,
            comments=[{}],
            reviews=[{"submittedAt": stamp(11)}, {"submittedAt": stamp(10)}],
        )
        pr = parse_pr(data, review_comments=3)
        self.assertEqual(pr.comments, 6)
        self.assertEqual(pr.first_review, at(10))

    def test_a_missing_field_is_an_error(self) -> None:
        data = pr_json(1, "b", 9, 10)
        del data["files"]
        with self.assertRaises(StatsError):
            parse_pr(data, 0)


class ClassifyTest(unittest.TestCase):
    def test_a_failed_ctest_step_counts_as_tests_not_build(self) -> None:
        self.assertEqual(
            classify(Job("build (linux-gcc)", True, ("ctest",))),
            [("build", False), ("tests", True)],
        )

    def test_a_failed_build_step_counts_as_build(self) -> None:
        self.assertEqual(classify(Job("build (linux-gcc)", True, ("build",))), [("build", True)])

    def test_jobs_map_to_their_category(self) -> None:
        names = {
            "hygiene": "lint",
            "lint": "lint",
            "sanitizers": "tests",
            "fuzz-short": "tests",
            "window-smoke (macos)": "tests",
            "guardrails": "guardrails",
            "test-list-head": "guardrails",
        }
        for name, category in names.items():
            self.assertEqual(classify(Job(name, False, ())), [(category, False)], name)

    def test_an_unknown_job_is_an_error(self) -> None:
        with self.assertRaises(StatsError):
            classify(Job("deploy", False, ()))


class AssignRunsTest(unittest.TestCase):
    def test_a_run_goes_to_the_pr_open_on_its_branch_at_the_time(self) -> None:
        first = parse_pr(pr_json(1, "m0/a", 9, 10), 0)
        second = parse_pr(pr_json(2, "m0/a", 11, 12), 0)
        runs = [Run("ci", "m0/a", at(9, 30), ()), Run("ci", "m0/a", at(11, 30), ())]
        runs.append(Run("ci", "m0/a", at(10, 30), ()))  # a PR closed without merging
        by_pr = assign_runs([first, second], runs)
        self.assertEqual([r.created for r in by_pr[1]], [at(9, 30)])
        self.assertEqual([r.created for r in by_pr[2]], [at(11, 30)])


class MainTest(unittest.TestCase):
    def write(self, folder: Path) -> None:
        prs = [
            pr_json(1, "m0/a", 9, 10, labels=[{"name": "approved-exception"}]),
            pr_json(2, "m0/b", 9, 13, title='Revert "chore: PR 1"'),
        ]
        (folder / "prs.json").write_text(json.dumps(prs), encoding="utf-8")
        (folder / "pulls").mkdir()
        (folder / "jobs").mkdir()
        for number in (1, 2):
            (folder / "pulls" / f"{number}.json").write_text('{"review_comments": 0}')
        runs = [
            {"id": 7, "name": "ci", "head_branch": "m0/a", "created_at": stamp(9, 10)},
            {"id": 8, "name": "guardrails", "head_branch": "m0/a", "created_at": stamp(9, 10)},
            {"id": 9, "name": "ci", "head_branch": "m0/b", "created_at": stamp(9, 20)},
        ]
        (folder / "runs.json").write_text(json.dumps([{"workflow_runs": runs}]))
        jobs = {
            7: [job("build (linux-gcc)", "ctest"), job("lint")],
            8: [job("guardrails", "guardrails")],
            9: [job("build (linux-gcc)"), job("lint", "c_lint")],
        }
        for run_id, run_jobs in jobs.items():
            (folder / "jobs" / f"{run_id}.json").write_text(json.dumps([{"jobs": run_jobs}]))

    def test_the_table_has_every_metric(self) -> None:
        with tempfile.TemporaryDirectory() as name:
            self.write(Path(name))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(main([name]), 0)
        cells = [
            [cell.strip() for cell in line.strip("|").split("|")]
            for line in out.getvalue().splitlines()
            if line.startswith("| ") and "Metric" not in line
        ]
        rows = dict(cells)
        self.assertEqual(rows["PRs merged"], "2")
        self.assertEqual(rows["Changed lines (excluding generated files)"], "24")
        self.assertEqual(rows["Median time from PR open to merge"], "2.5 h")
        self.assertEqual(rows["CI runs per PR (median)"], "1")
        self.assertEqual(
            rows["CI failure rate by job (build / lint / tests / E2E / guardrails)"].strip(),
            "build 0/2 (0%) / lint 1/2 (50%) / tests 1/1 (100%) / E2E 0/0 / guardrails 1/1 (100%)",
        )
        self.assertEqual(rows["Reverted PRs"], "1")
        self.assertEqual(rows["`approved-exception` labels requested / granted"], "1 / 1")

    def test_a_broken_folder_fails(self) -> None:
        with tempfile.TemporaryDirectory() as name, contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(main([name]), 1)


if __name__ == "__main__":
    unittest.main()
