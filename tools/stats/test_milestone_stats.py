"""Tests for milestone_stats.py: run by tools/lint/py_lint.sh."""

from __future__ import annotations

import contextlib
import io
import json
import tempfile
import unittest
from datetime import UTC, datetime
from pathlib import Path

from milestone_stats import (
    Job,
    Run,
    StatsError,
    assign_runs,
    classify,
    main,
    parse_pr,
    parse_runs,
)

DETAIL: dict[str, object] = {"changed_files": 1, "comments": 0, "review_comments": 0}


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
        "headRefOid": f"sha{number}",
        "createdAt": stamp(opened),
        "mergedAt": stamp(merged),
        "labels": [],
        "comments": [],
        "reviews": [],
        "files": [{"path": "src/a.c", "additions": 10, "deletions": 2}],
    }
    data.update(extra)
    return data


def job_json(
    name: str, conclusion: str = "success", attempt: int = 1, **steps: str
) -> dict[str, object]:
    return {
        "name": name,
        "run_attempt": attempt,
        "conclusion": conclusion,
        "steps": [{"name": step, "conclusion": c} for step, c in steps.items()],
    }


def build(conclusion: str, *, build_step: str = "success", ctest: str = "success") -> Job:
    return Job("build (linux-gcc)", conclusion, (("build", build_step), ("ctest", ctest)))


class ParsePrTest(unittest.TestCase):
    def test_generated_files_are_not_changed_lines(self) -> None:
        files = [
            {"path": "src/a.c", "additions": 10, "deletions": 2},
            {"path": "third_party/licenses/SDL3.txt", "additions": 900, "deletions": 0},
        ]
        detail = DETAIL | {"changed_files": 2}
        self.assertEqual(parse_pr(pr_json(1, "b", 9, 10, files=files), detail).changed_lines, 12)

    def test_owner_and_agent_reviews_are_counted_apart(self) -> None:
        comments = [
            {"body": "## Agent review\n\n1. Missing test.", "createdAt": stamp(9, 20)},
            {"body": "## Owner review (from chat)\n\nRename it.", "createdAt": stamp(9, 30)},
            {"body": "Pushed the fix.", "createdAt": stamp(9, 40)},
            {"body": "## Agent reviewer notes", "createdAt": stamp(9, 50)},
        ]
        reviews = [
            {"submittedAt": stamp(11), "body": "please rename"},
            {"submittedAt": stamp(10), "body": ""},
        ]
        data = pr_json(1, "b", 9, 12, comments=comments, reviews=reviews)
        pr = parse_pr(data, DETAIL | {"comments": 4, "review_comments": 3})
        self.assertEqual((pr.owner_reviews, pr.agent_reviews), (5, 1))
        self.assertEqual(pr.first_review, at(9, 20))

    def test_an_agent_review_alone_starts_the_first_review(self) -> None:
        comments = [{"body": "## Agent review\n\nNone.", "createdAt": stamp(9, 15)}]
        pr = parse_pr(pr_json(1, "b", 9, 10, comments=comments), DETAIL | {"comments": 1})
        self.assertEqual((pr.owner_reviews, pr.agent_reviews, pr.first_review), (0, 1, at(9, 15)))

    def test_a_truncated_list_or_a_missing_field_is_an_error(self) -> None:
        with self.assertRaises(StatsError):
            parse_pr(pr_json(1, "b", 9, 10), DETAIL | {"changed_files": 101})
        data = pr_json(1, "b", 9, 10)
        del data["headRefName"]
        with self.assertRaises(StatsError):
            parse_pr(data, DETAIL)
        for comment in ({"createdAt": stamp(9)}, {"body": "## Owner review (from chat)"}):
            data = pr_json(1, "b", 9, 10, comments=[comment])
            with self.assertRaises(StatsError):
                parse_pr(data, DETAIL | {"comments": 1})


class ParseRunsTest(unittest.TestCase):
    def setUp(self) -> None:
        self.run_json: dict[str, object] = {
            "id": 7,
            "name": "ci",
            "head_branch": "m0/a",
            "head_sha": "s",
            "created_at": stamp(9),
        }

    def test_each_attempt_is_its_own_run(self) -> None:
        jobs = [job_json("lint", "failure", 1, c_lint="failure"), job_json("lint", "success", 2)]
        runs = parse_runs(self.run_json, jobs)
        self.assertEqual(
            [(r.attempt, r.jobs[0].conclusion) for r in runs], [(1, "failure"), (2, "success")]
        )

    def test_a_finished_run_without_jobs_is_an_error(self) -> None:
        with self.assertRaises(StatsError):
            parse_runs(self.run_json | {"conclusion": "success"}, [])

    def test_a_run_cancelled_before_its_jobs_is_not_counted(self) -> None:
        self.assertEqual(parse_runs(self.run_json | {"conclusion": "cancelled"}, []), [])

    def test_a_run_that_failed_to_start_is_not_counted(self) -> None:
        self.assertEqual(parse_runs(self.run_json | {"conclusion": "startup_failure"}, []), [])


class ClassifyTest(unittest.TestCase):
    def test_a_ctest_step_counts_toward_tests_whether_it_passes_or_fails(self) -> None:
        self.assertEqual(classify(build("success")), [("build", False), ("tests", False)])
        self.assertEqual(
            classify(build("failure", ctest="failure")), [("build", False), ("tests", True)]
        )

    def test_a_failed_build_step_counts_as_build_and_skips_the_tests(self) -> None:
        self.assertEqual(
            classify(build("failure", build_step="failure", ctest="skipped")), [("build", True)]
        )

    def test_a_timeout_fails_and_cancelled_or_skipped_jobs_are_not_counted(self) -> None:
        self.assertEqual(classify(Job("lint", "timed_out", ())), [("lint", True)])
        self.assertEqual(classify(Job("lint", "cancelled", ())), [])
        self.assertEqual(classify(Job("window-smoke (${{ matrix.name", "skipped", ())), [])

    def test_a_job_still_running_or_an_unknown_name_is_an_error(self) -> None:
        with self.assertRaises(StatsError):
            classify(Job("lint", None, ()))
        with self.assertRaises(StatsError):
            classify(Job("deploy", "success", ()))

    def test_jobs_map_to_their_category(self) -> None:
        names = {
            "hygiene": "lint",
            "sanitizers": "tests",
            "fuzz-short": "tests",
            "golden-diff": "tests",
            "assets": "build",
            "window-smoke (macos)": "tests",
            "guardrails": "guardrails",
            "test-list-head": "guardrails",
        }
        for name, category in names.items():
            self.assertEqual(classify(Job(name, "success", ())), [(category, False)], name)


class AssignRunsTest(unittest.TestCase):
    def test_a_run_goes_to_the_pr_open_on_its_branch_at_the_time(self) -> None:
        first = parse_pr(pr_json(1, "m0/a", 9, 10), DETAIL)
        second = parse_pr(pr_json(2, "m0/a", 11, 12), DETAIL)
        times = [at(9, 30), at(10), at(10, 30), at(11, 30)]  # 10:30: a PR closed unmerged
        runs = [Run("ci", "m0/a", "s", 1, t, ()) for t in times]
        by_pr = assign_runs([first, second], runs)
        self.assertEqual([r.created for r in by_pr[1]], [at(9, 30)])
        self.assertEqual([r.created for r in by_pr[2]], [at(11, 30)])


class MainTest(unittest.TestCase):
    def write(self, folder: Path) -> None:
        prs = [
            pr_json(
                1,
                "m0/a",
                9,
                12,
                labels=[{"name": "approved-exception"}],
                reviews=[{"submittedAt": stamp(9, 30), "body": "fix the name"}],
            ),
            pr_json(
                2,
                "m0/b",
                9,
                13,
                title="revert(ci): undo PR 1",
                labels=[{"name": "approved-exception"}],
                comments=[{"body": "## Agent review\n\nNone.", "createdAt": stamp(9, 5)}],
            ),
        ]
        (folder / "prs.json").write_text(json.dumps(prs), encoding="utf-8")
        (folder / "pulls").mkdir()
        (folder / "jobs").mkdir()
        for number, comment_count in ((1, 0), (2, 1)):
            detail = DETAIL | {"comments": comment_count}
            (folder / "pulls" / f"{number}.json").write_text(json.dumps(detail))

        def run(run_id: int, name: str, branch: str, sha: str, minute: int) -> dict[str, object]:
            created = stamp(9 + minute // 60, minute % 60)
            return {
                "id": run_id,
                "name": name,
                "head_branch": branch,
                "head_sha": sha,
                "created_at": created,
            }

        runs = [
            run(7, "ci", "m0/a", "old", 10),
            run(8, "guardrails", "m0/a", "sha1", 40),
            run(9, "ci", "m0/a", "sha1", 40),
            run(10, "ci", "m0/b", "sha2", 20),
        ]
        (folder / "runs.json").write_text(json.dumps([{"total_count": 4, "workflow_runs": runs}]))
        jobs = {
            7: [job_json("build (linux-gcc)", "failure", build="success", ctest="failure")],
            8: [job_json("guardrails", "failure", guardrails="failure")],
            9: [job_json("lint", "cancelled"), job_json("lint", "success", 2)],
            10: [job_json("build (linux-gcc)", build="success", ctest="success")],
        }
        for run_id, run_jobs in jobs.items():
            (folder / "jobs" / f"{run_id}.json").write_text(json.dumps([{"jobs": run_jobs}]))

    def table(self, folder: str) -> dict[str, str]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(main([folder]), 0)
        cells = [
            [cell.strip() for cell in line.strip("|").split("|")]
            for line in out.getvalue().splitlines()
            if line.startswith("| ") and "Metric" not in line
        ]
        return dict(cells)

    def test_the_table_has_every_metric(self) -> None:
        with tempfile.TemporaryDirectory() as name:
            self.write(Path(name))
            rows = self.table(name)
        self.assertEqual(
            rows,
            {
                "PRs merged": "2",
                "Changed lines (excluding generated files)": "24",
                "Median time from PR open to merge": "3.5 h",
                "CI runs per PR (median)": "1.5",
                "CI failure rate by job (build / lint / tests / E2E / guardrails)": (
                    "build 0/2 (0%) / lint 0/1 (0%) / tests 1/2 (50%) / E2E 0/0"
                    " / guardrails 1/1 (100%)"
                ),
                "Review comments per PR (median)": "owner 0.5, agent 0.5",
                "Pushes after the first review (median)": "1 (2 reviewed PRs)",
                "Reverted PRs (revert PRs merged)": "1",
                "`approved-exception` labels requested / granted": "2 / 2",
            },
        )

    def test_a_capped_runs_list_or_a_broken_folder_fails(self) -> None:
        with tempfile.TemporaryDirectory() as name, contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(main([name]), 1)
            self.write(Path(name))
            runs = json.loads((Path(name) / "runs.json").read_text())
            runs[0]["total_count"] = 1000
            (Path(name) / "runs.json").write_text(json.dumps(runs))
            self.assertEqual(main([name]), 1)


if __name__ == "__main__":
    unittest.main()
