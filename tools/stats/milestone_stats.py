"""Computes one milestone's numbers for its retro (docs/BRIEF.md §15).

tools/stats/milestone_stats.sh fetches the data with `gh`; this reads it and
prints the Numbers table of docs/retros/TEMPLATE.md as Markdown. It reads
files only, and runs nothing.

Usage: tools/stats/milestone_stats.py <folder>
    <folder> holds prs.json, pulls/<number>.json, runs.json, and jobs/<id>.json.

What each row counts:
- A CI run belongs to the merged PR that was open on its branch when the run
    started. GitHub leaves a run's pull_requests field empty for stacked PRs.
- A job passes or fails; a cancelled or skipped job isn't counted, and a
    timeout is a failure. A job with a `ctest` step that ran counts toward
    tests through that step, and toward its own category through the rest.
- CI runs per PR: attempts of the `ci` workflow with at least one counted job.
- Review comments: comments by people (not bots), reviews with a body, and
    inline review comments.
- Pushes after the first review: `ci` runs (first attempts) that started after
    it. Each push to a PR starts one, and a rebase can't rewrite them.
- Reverted PRs: merged PRs whose title starts with `revert:`, `revert(…):`, or
    `Revert "`.
- Labels requested: PRs whose final commit failed a guardrails or test-list
    job, or that carry approved-exception (the owner may add it before the
    check runs). Granted: PRs merged with it.
"""

from __future__ import annotations

import json
import re
import statistics
import sys
from collections.abc import Iterable, Sequence
from dataclasses import dataclass
from datetime import UTC, datetime
from pathlib import Path
from typing import Literal

type Json = dict[str, object]
type Outcome = Literal["pass", "fail", "uncounted"]

EXCEPTION_LABEL = "approved-exception"
# Verbatim license text counts as generated for the size limit (M00 design
# note, decision 5). Built assets are never committed (ADR 0001).
GENERATED = ("third_party/licenses/",)
CATEGORIES = ("build", "lint", "tests", "E2E", "guardrails")
# Each job belongs to the first category whose name prefix it starts with.
JOB_CATEGORIES = (
    ("build", "build"),
    ("hygiene", "lint"),
    ("lint", "lint"),
    ("sanitizers", "tests"),
    ("fuzz", "tests"),
    ("window-smoke", "tests"),
    ("e2e", "E2E"),
    ("guardrails", "guardrails"),
    ("test-list", "guardrails"),
)
TEST_STEP = "ctest"
OUTCOMES: dict[str, Outcome] = {
    "success": "pass",
    "failure": "fail",
    "timed_out": "fail",
    "cancelled": "uncounted",
    "skipped": "uncounted",
}
REVERT = re.compile(r'^(?:revert[:(]|Revert ")', re.IGNORECASE)


@dataclass(frozen=True)
class Pr:
    number: int
    title: str
    branch: str
    head_sha: str
    opened: datetime
    merged: datetime
    changed_lines: int
    labels: frozenset[str]
    comments: int
    first_review: datetime | None


@dataclass(frozen=True)
class Job:
    name: str
    conclusion: str | None
    steps: tuple[tuple[str, str | None], ...]


@dataclass(frozen=True)
class Run:
    workflow: str
    branch: str
    head_sha: str
    attempt: int
    created: datetime
    jobs: tuple[Job, ...]


class StatsError(ValueError):
    """GitHub's data, or a job name, without the expected shape."""

    def __init__(self, what: str) -> None:
        super().__init__(f"unexpected data: {what}")


def utc(text: object) -> datetime:
    if not isinstance(text, str):
        raise StatsError(repr(text))
    return datetime.fromisoformat(text).astimezone(UTC)


def _items(data: object, key: str) -> list[Json]:
    items = data.get(key) if isinstance(data, dict) else None
    if not isinstance(items, list) or not all(isinstance(item, dict) for item in items):
        raise StatsError(key)
    return items


def _int(data: Json, key: str) -> int:
    value = data.get(key)
    if not isinstance(value, int):
        raise StatsError(key)
    return value


def _str(data: Json, key: str) -> str:
    value = data.get(key)
    if not isinstance(value, str) or not value:
        raise StatsError(key)
    return value


def _is_person(comment: Json) -> bool:
    author = comment.get("author")
    login = author.get("login") if isinstance(author, dict) else None
    if not isinstance(login, str):
        raise StatsError("author")
    return not login.endswith("[bot]") and not login.startswith("app/")


def parse_pr(data: Json, detail: Json) -> Pr:
    """One PR from `gh pr view --json`, checked against its REST `detail`
    so that a truncated list fails instead of counting short."""
    files = _items(data, "files")
    comments = _items(data, "comments")
    if len(files) != _int(detail, "changed_files") or len(comments) != _int(detail, "comments"):
        what = f"PR {_int(data, 'number')} files or comments, truncated"
        raise StatsError(what)
    changed = sum(
        _int(f, "additions") + _int(f, "deletions")
        for f in files
        if not _str(f, "path").startswith(GENERATED)
    )
    reviews = _items(data, "reviews")
    review_times = sorted(utc(r.get("submittedAt")) for r in reviews)
    return Pr(
        number=_int(data, "number"),
        title=_str(data, "title"),
        branch=_str(data, "headRefName"),
        head_sha=_str(data, "headRefOid"),
        opened=utc(data.get("createdAt")),
        merged=utc(data.get("mergedAt")),
        changed_lines=changed,
        labels=frozenset(_str(label, "name") for label in _items(data, "labels")),
        comments=sum(map(_is_person, comments))
        + sum(bool(r.get("body")) for r in reviews)
        + _int(detail, "review_comments"),
        first_review=review_times[0] if review_times else None,
    )


def parse_runs(run: Json, jobs: Iterable[Json]) -> list[Run]:
    """One Run per attempt, from a workflow run and its jobs (filter=all)."""
    attempts: dict[int, list[Job]] = {}
    for job in jobs:
        steps = job.get("steps") or []
        if not isinstance(steps, list) or not all(isinstance(s, dict) for s in steps):
            raise StatsError("steps")
        conclusion = job.get("conclusion")
        attempts.setdefault(_int(job, "run_attempt"), []).append(
            Job(
                name=_str(job, "name"),
                conclusion=conclusion if isinstance(conclusion, str) else None,
                steps=tuple(
                    (_str(s, "name"), c if isinstance(c := s.get("conclusion"), str) else None)
                    for s in steps
                ),
            )
        )
    if not attempts:
        what = f"run {_int(run, 'id')} has no jobs"
        raise StatsError(what)
    return [
        Run(
            workflow=_str(run, "name"),
            branch=_str(run, "head_branch"),
            head_sha=_str(run, "head_sha"),
            attempt=attempt,
            created=utc(run.get("created_at")),
            jobs=tuple(jobs_of_attempt),
        )
        for attempt, jobs_of_attempt in sorted(attempts.items())
    ]


def assign_runs(prs: Sequence[Pr], runs: Iterable[Run]) -> dict[int, list[Run]]:
    """Each run goes to the merged PR open on its branch when it started."""
    by_pr: dict[int, list[Run]] = {pr.number: [] for pr in prs}
    for run in runs:
        for pr in prs:
            if pr.branch == run.branch and pr.opened <= run.created < pr.merged:
                by_pr[pr.number].append(run)
                break
    return by_pr


def outcome(conclusion: str | None) -> Outcome:
    """A finished job's or step's conclusion; anything else is an error, so a
    run still in progress or a new conclusion can't count silently."""
    if conclusion not in OUTCOMES:
        what = f"conclusion {conclusion!r}"
        raise StatsError(what)
    return OUTCOMES[conclusion]


def classify(job: Job) -> list[tuple[str, bool]]:
    """The categories one job counts toward, and whether it failed in each."""
    result = outcome(job.conclusion)
    if result == "uncounted":
        return []
    category = next((c for prefix, c in JOB_CATEGORIES if job.name.startswith(prefix)), None)
    if category is None:
        what = f"job {job.name!r}, add it to JOB_CATEGORIES"
        raise StatsError(what)
    tests = [outcome(c) for name, c in job.steps if name == TEST_STEP]
    ran = [t for t in tests if t != "uncounted"]
    if category == "tests" or not ran:
        return [(category, result == "fail")]
    tests_failed = "fail" in ran
    others_failed = any(outcome(c) == "fail" for name, c in job.steps if name != TEST_STEP) or (
        result == "fail" and not tests_failed
    )
    return [(category, others_failed), ("tests", tests_failed)]


def _median(values: Sequence[float]) -> str:
    return f"{statistics.median(values):g}" if values else "n/a"


def summarize(prs: Sequence[Pr], runs_by_pr: dict[int, list[Run]]) -> list[tuple[str, str]]:
    """The rows of the Numbers table in docs/retros/TEMPLATE.md."""
    totals = dict.fromkeys(CATEGORIES, 0)
    failures = dict.fromkeys(CATEGORIES, 0)
    ci_runs: list[int] = []
    pushes_after_review: list[int] = []
    needed_label = 0
    for pr in prs:
        counted_runs = 0
        final_guardrails_failed = False
        for run in runs_by_pr[pr.number]:
            counts = [c for job in run.jobs for c in classify(job)]
            counted_runs += run.workflow == "ci" and bool(counts)
            for category, failed in counts:
                totals[category] += 1
                failures[category] += failed
                final_guardrails_failed |= (
                    category == "guardrails" and failed and run.head_sha == pr.head_sha
                )
        ci_runs.append(counted_runs)
        needed_label += final_guardrails_failed or EXCEPTION_LABEL in pr.labels
        if pr.first_review is not None:
            review = pr.first_review
            pushes_after_review.append(
                sum(
                    r.workflow == "ci" and r.attempt == 1 and r.created > review
                    for r in runs_by_pr[pr.number]
                )
            )
    rates = " / ".join(
        f"{c} {failures[c]}/{totals[c]}"
        + (f" ({failures[c] / totals[c]:.0%})" if totals[c] else "")
        for c in CATEGORIES
    )
    hours = [(pr.merged - pr.opened).total_seconds() / 3600 for pr in prs]
    return [
        ("PRs merged", str(len(prs))),
        ("Changed lines (excluding generated files)", str(sum(pr.changed_lines for pr in prs))),
        ("Median time from PR open to merge", f"{statistics.median(hours):.1f} h"),
        ("CI runs per PR (median)", _median(ci_runs)),
        ("CI failure rate by job (build / lint / tests / E2E / guardrails)", rates),
        ("Review comments per PR (median)", _median([pr.comments for pr in prs])),
        (
            "Pushes after the first review (median)",
            f"{_median(pushes_after_review)} ({len(pushes_after_review)} reviewed PRs)",
        ),
        ("Reverted PRs (revert PRs merged)", str(sum(bool(REVERT.match(pr.title)) for pr in prs))),
        (
            f"`{EXCEPTION_LABEL}` labels requested / granted",
            f"{needed_label} / {sum(EXCEPTION_LABEL in pr.labels for pr in prs)}",
        ),
    ]


def render(rows: Sequence[tuple[str, str]]) -> str:
    lines = ["| Metric | Value |", "|---|---|"]
    lines += [f"| {metric} | {value} |" for metric, value in rows]
    return "\n".join(lines)


def _json(path: Path) -> object:
    return json.loads(path.read_text(encoding="utf-8"))


def _pages(path: Path, key: str) -> list[Json]:
    """Every item under `key` in a `gh api --paginate --slurp` file. A file
    whose pages report a total_count checks it, so a capped list fails."""
    pages = _json(path)
    if not isinstance(pages, list) or not pages:
        raise StatsError(str(path))
    items = [item for page in pages for item in _items(page, key)]
    total = pages[0].get("total_count") if isinstance(pages[0], dict) else None
    if isinstance(total, int) and total != len(items):
        what = f"{path} lists {len(items)} of {total}"
        raise StatsError(what)
    return items


def load(folder: Path) -> tuple[list[Pr], list[Run]]:
    """The PRs and runs that milestone_stats.sh fetched into `folder`."""
    listed = _json(folder / "prs.json")
    if not isinstance(listed, list) or not all(isinstance(data, dict) for data in listed):
        raise StatsError("prs.json")
    prs = []
    for data in listed:
        detail = _json(folder / "pulls" / f"{_int(data, 'number')}.json")
        if not isinstance(detail, dict):
            raise StatsError("pulls")
        prs.append(parse_pr(data, detail))
    runs = []
    for run in _pages(folder / "runs.json", "workflow_runs"):
        runs += parse_runs(run, _pages(folder / "jobs" / f"{_int(run, 'id')}.json", "jobs"))
    return sorted(prs, key=lambda pr: pr.number), runs


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        prs, runs = load(Path(argv[0]))
        rows = summarize(prs, assign_runs(prs, runs)) if prs else []
    except (StatsError, OSError, json.JSONDecodeError) as error:
        print(f"milestone_stats: {error}", file=sys.stderr)
        return 1
    if not rows:
        print("milestone_stats: no PRs in the folder", file=sys.stderr)
        return 1
    print(f"PRs: {', '.join(f'#{pr.number}' for pr in prs)}\n")
    print(render(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
