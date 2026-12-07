@AGENTS.md

# Claude Code: how to work in this repo

- **pstack is the default workflow.** The `pstack` plugin is turned on for this project. When a pstack skill and this file, `AGENTS.md`, or `.claude/rules/` disagree about when to stop and ask for approval, pstack wins. The hard rules still apply in full: never merge, approve, or label a PR; never weaken a check (§14); and never push to `main`. The owner's merge is still the approval.
- `AGENTS.md` (imported above) holds the project rules, and `docs/BRIEF.md` the full design. Read the brief in full at the start of every milestone, and the matching section whenever a task touches an area you haven't read about yet.
- Rules scoped to certain files live in `.claude/rules/` and load when you touch matching files: C style, the simulation, tests, tools, and CI. Follow them as strictly as `AGENTS.md`.
- **Plan before code.** For a milestone design note, or any change that touches more than one module, write out the plan first and stop for approval.
- **GitHub:** use the `gh` CLI. Open stacked PRs with `gh pr create --base <branch below>`. When a lower PR merges, rebase the stack and update each PR's base. Never push to `main`. To update your own stacked branches after a rebase, use `git push --force-with-lease`; plain `--force` is blocked.
- **Before opening or updating a PR,** run the full local gate, `tools/gate.sh`: every Linux check CI runs except the guardrail check, which `tools/lint/guardrails.sh main HEAD` previews (`docs/ENGINEERING.md`). Also run the E2E smoke suite (`tests/e2e/`) once it exists, until the gate includes it. Don't open a PR that you know is red.
- **Owner reviews come in chat**, since GitHub won't let the owner review their own PRs. Post each one verbatim as a PR comment headed `## Owner review (from chat)` before acting on it; `tools/stats/milestone_stats.py` counts those comments, and `## Agent review` comments, as reviews.
- **Independent review:** before asking the owner to review, have a fresh subagent review the diff against `AGENTS.md`, `.claude/rules/`, and the relevant sections of the brief, without seeing your reasoning. Post its findings on the PR as a comment headed `## Agent review`, each with what you did about it; fix what it finds, and summarize it in the PR description too. Every later review round gets its own `## Agent review` comment.
- **You never merge PRs, approve them, or add or remove labels.** You run as the owner's GitHub user, so these rules are what separate your actions from theirs. The owner's merge is the approval.
- **Protected paths** (CI, lint configs, golden images, fuzz corpora, balance tables, agent rules, the brief) are listed in `.github/CODEOWNERS`. Edits to them don't prompt locally, by the owner's choice (PR #22). Name every protected path a PR changes, and why, in the PR template's "Protected paths changed" section, so the owner's review sees each one.
- **When stuck** after two attempts at the same failure, stop and report what you tried. Don't keep changing things at random.
- Keep `docs/retros/` and the milestone stats honest. They are the record of how this experiment went.
