# GitHub setup (owner only)

The guardrails in `docs/BRIEF.md` §14 depend on these repository settings. An agent can't change them, so the owner does this once, before handing the repo to the agent.

## 1. Protect `main`
Settings → Rules → Rulesets → new branch ruleset targeting `main`:
- [ ] Require a pull request before merging
  - [ ] Required approvals: **0**, and **no** "Require review from Code Owners". Claude Code uses your account, and GitHub doesn't let you approve your own PRs, so these would block every PR. **Your merge is the approval**; Claude Code is not allowed to merge.
- [ ] Require status checks to pass (add the CI jobs once M0 creates them; keep the list up to date)
  - [ ] Require branches to be up to date before merging
- [ ] Require linear history
- [ ] Block force pushes
- [ ] Restrict deletions
- [ ] No bypass list, or only yourself

## 2. Actions
Settings → Actions → General:
- [ ] Workflow permissions: **Read repository contents** (read-only `GITHUB_TOKEN` by default)
- [ ] Turn off "Allow GitHub Actions to create and approve pull requests"
- [ ] Fork PR workflows: require approval for all outside contributors

## 3. Labels
- [ ] Create the label `approved-exception`. Only you apply it; Claude Code is denied label commands locally (`.claude/settings.json`). The guardrail check (`tools/lint/guardrails.py`, written in M0) reads it.

## 4. Pages
- [ ] Settings → Pages → Source: **Deploy from a branch**, branch **`gh-pages`**, folder **`/ (root)`**. The gallery is published there, `main`'s at the root and each PR's at `pr/<number>/` (`docs/ENGINEERING.md`), and later the balance reports. The branch appears after the first publish, so pick it once `pages.yml` has run on `main`.

## 5. Security
- [ ] Turn on Dependabot alerts and Dependabot version updates (the agent adds `.github/dependabot.yml` for GitHub Actions in M0)
- [ ] Turn on secret scanning and push protection

## 6. The agent's access (Claude Code runs as you)

Claude Code uses your own GitHub user. GitHub can't tell its actions apart from yours, so the guardrails rest on four things: a token without admin rights, the local deny rules, CI, and the fact that **only you merge**.

- [ ] Create a **fine-grained token on your account**, for this repo only, with: Contents read/write, Pull requests read/write, Workflows read/write (needed for `.github/workflows/`), Actions read, Metadata read. **No Administration**, so Claude Code can't change branch rules or settings even though it acts as you.
- [ ] Start Claude Code with that token instead of your normal `gh` login: `GH_TOKEN=<token> claude`. Your normal login, which has admin rights, stays for your own use.
- [ ] Leave the ruleset's bypass list **empty**, so the rules apply to you as admin too.
- [ ] To tell Claude's commits apart in history, the `Co-Authored-By` trailer Claude Code adds is enough. No separate git identity is needed.
