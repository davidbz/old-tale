"""Computes one milestone's numbers for its retro (docs/BRIEF.md §15).

tools/stats/milestone_stats.sh fetches the data with `gh`; this reads it and
prints the Numbers table of docs/retros/TEMPLATE.md as Markdown. It reads
files only, and runs nothing.

Usage: tools/stats/milestone_stats.py <folder>
    <folder> holds prs.json, pulls/<number>.json, runs.json, and jobs/<id>.json.
"""

from __future__ import annotations

import json
import statistics
import sys
from collections.abc import Iterable, Sequence
from dataclasses import dataclass
from datetime import UTC, datetime
from pathlib import Path

type Json = dict[str, object]

EXCEPTION_LABEL = "approved-exception"
# Verbatim license text counts as generated for the size limit (M00 design
# note, decision 5). Built assets are never committed (ADR 0001).
GENERATED = ("third_party/licenses/",)
CATEGORIES = ("build", "lint", "tests", "E2E", "guardrails")
# Each job belongs to the first category whose name prefix it starts with. A
# failed `ctest` step counts as tests, whichever job it ran in.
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


@dataclass(frozen=True)
class Pr:
    number: int
    title: str
    branch: str
    opened: datetime
    merged: datetime
    changed_lines: int
    labels: frozenset[str]
    comments: int
    first_review: datetime | None
    commits: tuple[datetime, ...]


@dataclass(frozen=True)
class Job:
    name: str
    failed: bool
    failed_steps: tuple[str, ...]


@dataclass(frozen=True)
class Run:
    workflow: str
    branch: str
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


def parse_pr(data: Json, review_comments: int) -> Pr:
    """One PR from `gh pr list --json`, plus its inline review comment count."""
    files = _items(data, "files")
    changed = sum(
        _int(f, "additions") + _int(f, "deletions")
        for f in files
        if not str(f.get("path", "")).startswith(GENERATED)
    )
    reviews = sorted(utc(r.get("submittedAt")) for r in _items(data, "reviews"))
    return Pr(
        number=_int(data, "number"),
        title=str(data.get("title", "")),
        branch=str(data.get("headRefName", "")),
        opened=utc(data.get("createdAt")),
        merged=utc(data.get("mergedAt")),
        changed_lines=changed,
        labels=frozenset(str(label.get("name")) for label in _items(data, "labels")),
        comments=len(_items(data, "comments")) + len(reviews) + review_comments,
        first_review=reviews[0] if reviews else None,
        commits=tuple(utc(c.get("committedDate")) for c in _items(data, "commits")),
    )


def parse_runs(run: Json, jobs: Iterable[Json]) -> list[Run]:
    """One Run per attempt, from a workflow run and its jobs (filter=all)."""
    attempts: dict[int, list[Job]] = {}
    for job in jobs:
        steps = _items(job, "steps") if job.get("steps") is not None else []
        attempts.setdefault(_int(job, "run_attempt"), []).append(
            Job(
                name=str(job.get("name", "")),
                failed=job.get("conclusion") == "failure",
                failed_steps=tuple(
                    str(s.get("name")) for s in steps if s.get("conclusion") == "failure"
                ),
            )
        )
    return [
        Run(str(run.get("name")), str(run.get("head_branch")), utc(run.get("created_at")), tuple(j))
        for _, j in sorted(attempts.items())
    ]


def assign_runs(prs: Sequence[Pr], runs: Iterable[Run]) -> dict[int, list[Run]]:
    """Each run goes to the PR open on its branch when it started. GitHub's own
    pull_requests field is empty for stacked PRs, so it can't be used."""
    by_pr: dict[int, list[Run]] = {pr.number: [] for pr in prs}
    for run in runs:
        for pr in prs:
            if pr.branch == run.branch and pr.opened <= run.created <= pr.merged:
                by_pr[pr.number].append(run)
                break
    return by_pr


def classify(job: Job) -> list[tuple[str, bool]]:
    """The categories one job counts toward, and whether it failed in each."""
    category = next((c for prefix, c in JOB_CATEGORIES if job.name.startswith(prefix)), None)
    if category is None:
        raise StatsError(job.name)
    if TEST_STEP not in job.failed_steps:
        return [(category, job.failed)]
    other_failures = any(step != TEST_STEP for step in job.failed_steps)
    if category == "tests":
        return [("tests", True)]
    return [(category, other_failures), ("tests", True)]


def _median(values: Sequence[float]) -> float | None:
    return statistics.median(values) if values else None


def _number(value: float | None, unit: str = "") -> str:
    if value is None:
        return "n/a"
    return f"{value:g}{unit}"


def summarize(prs: Sequence[Pr], runs_by_pr: dict[int, list[Run]]) -> list[tuple[str, str]]:
    """The rows of the Numbers table in docs/retros/TEMPLATE.md."""
    hours = [(pr.merged - pr.opened).total_seconds() / 3600 for pr in prs]
    ci_runs = [sum(r.workflow == "ci" for r in runs_by_pr[pr.number]) for pr in prs]
    reviewed = [pr for pr in prs if pr.first_review is not None]
    after_review = [
        sum(c > pr.first_review for c in pr.commits) for pr in reviewed if pr.first_review
    ]
    totals = dict.fromkeys(CATEGORIES, 0)
    failures = dict.fromkeys(CATEGORIES, 0)
    needed_label = 0
    for pr in prs:
        guardrails_failed = False
        for run in runs_by_pr[pr.number]:
            for job in run.jobs:
                for category, failed in classify(job):
                    totals[category] += 1
                    failures[category] += failed
                    guardrails_failed |= category == "guardrails" and failed
        needed_label += guardrails_failed
    rates = " / ".join(
        f"{c} {failures[c]}/{totals[c]}"
        + (f" ({failures[c] / totals[c]:.0%})" if totals[c] else "")
        for c in CATEGORIES
    )
    granted = sum(EXCEPTION_LABEL in pr.labels for pr in prs)
    reverts = sum(pr.title.startswith("Revert") for pr in prs)
    hours_median = _median(hours)
    return [
        ("PRs merged", str(len(prs))),
        ("Changed lines (excluding generated files)", str(sum(pr.changed_lines for pr in prs))),
        (
            "Median time from PR open to merge",
            _number(None if hours_median is None else round(hours_median, 1), " h"),
        ),
        ("CI runs per PR (median)", _number(_median(ci_runs))),
        ("CI failure rate by job (build / lint / tests / E2E / guardrails)", rates),
        ("Review comments per PR (median)", _number(_median([pr.comments for pr in prs]))),
        (
            "Commits pushed after the first review (median)",
            _number(_median(after_review)) + f" ({len(reviewed)} reviewed PRs)",
        ),
        ("Reverted PRs", str(reverts)),
        (f"`{EXCEPTION_LABEL}` labels requested / granted", f"{needed_label} / {granted}"),
    ]


def render(rows: Sequence[tuple[str, str]]) -> str:
    lines = ["| Metric | Value |", "|---|---|"]
    lines += [f"| {metric} | {value} |" for metric, value in rows]
    return "\n".join(lines)


def _json(path: Path) -> object:
    return json.loads(path.read_text(encoding="utf-8"))


def _pages(path: Path, key: str) -> list[Json]:
    """Every item under `key` in a `gh api --paginate --slurp` file."""
    pages = _json(path)
    if not isinstance(pages, list):
        raise StatsError(str(path))
    return [item for page in pages for item in _items(page, key)]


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
        prs.append(parse_pr(data, _int(detail, "review_comments")))
    runs = []
    for run in _pages(folder / "runs.json", "workflow_runs"):
        jobs = _pages(folder / "jobs" / f"{_int(run, 'id')}.json", "jobs")
        runs += parse_runs(run, jobs)
    return sorted(prs, key=lambda pr: pr.number), runs


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        prs, runs = load(Path(argv[0]))
        rows = summarize(prs, assign_runs(prs, runs))
    except (StatsError, OSError, json.JSONDecodeError) as error:
        print(f"milestone_stats: {error}", file=sys.stderr)
        return 1
    print(f"PRs: {', '.join(f'#{pr.number}' for pr in prs)}\n")
    print(render(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
