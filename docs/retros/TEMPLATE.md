# Retro: MNN, <milestone name>

- **Dates (UTC):** YYYY-MM-DD → YYYY-MM-DD
- **PRs:** #…, #…

## Numbers
Fill these in from `tools/stats/milestone_stats.sh <since> <until>`, with the milestone's UTC dates. The script's docstring defines each row.

| Metric | Value |
|---|---|
| PRs merged | |
| Changed lines (excluding generated files) | |
| Median time from PR open to merge | |
| CI runs per PR (median) | |
| CI failure rate by job (build / lint / tests / E2E / guardrails) | |
| Review comments per PR (median) | |
| Pushes after the first review (median) | |
| Reverted PRs (revert PRs merged) | |
| `approved-exception` labels requested / granted | |

## What went well

## Where the work drifted from the brief
Each item: what happened, and how it was caught (lint, CI, review, or playtest).

## Rules violated
Each item: the rule, how it was caught, and how it was fixed.

## Does it feel right?
Gameplay and visual feel, not only CI status. Link E2E videos or gallery pages.

## Changes to make
Proposed changes to `CLAUDE.md`, `AGENTS.md`, `.claude/rules/`, the brief, or CI, as concrete PRs.
