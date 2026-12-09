---
paths:
  - "tests/**"
  - "src/platform/input*"
---

# Testing

Test levels: unit → scenario (headless map + scripted commands) → determinism (replay with per-tick state hashes) → golden images → bot-vs-bot → **E2E against the shipped sandbox binary** → fuzzing.

- **Design for tests, without test hooks in game logic.** Time, randomness, and I/O are injected. If something is hard to test, change the design.
- **E2E scenarios** (`tests/e2e/*.scn`) drive the real sandbox through the scripted input source: mouse and keyboard in, query API and screenshots out. The query API is read-only.
- The E2E job tests the binary from the build job and never rebuilds it.
- A scenario that times out is a **failure**, never a skip.
- Every gameplay or UI feature adds or updates a scenario. Link its CI video in the PR.
- **Error paths are tested:** corrupt maps, truncated replays, bad data tables, and invalid packets each expect their specific `ot_err`.
- **Golden images:** never regenerate them to make a test pass. A change to golden images goes in its own PR, with the old and new images side by side and the reason for the change.
- **Hash goldens** (`tests/golden/determinism/`) are the one exception to the own-PR rule (ADR 0013). The PR that changes the hashed state re-records them with `test_determinism --write DIR`, quotes the first tick that differed, and says why the state changed. The run-twice check and all four CI builds pass with the new hashes. Never re-record one when the state wasn't meant to change.
- **Fuzzing:** every parser of outside input has a `libFuzzer` target in `tests/fuzz/` with a seed corpus. Every crash found becomes a regression test.
- Never delete or skip a test, lower a timeout, or shrink a corpus without the owner's `approved-exception` label.
