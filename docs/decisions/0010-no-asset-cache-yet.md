# 0010: No asset cache until the asset build passes 2 minutes

- **Status:** accepted
- **Date (UTC):** 2026-12-08
- **Source:** `docs/BRIEF.md` §13 (generated assets), ADR 0001, `docs/design/M01-asset-pipeline.md` (open question 6, confirmed by the owner)

## Context

§13 and ADR 0001 say generated assets are built in CI and cached by a hash of their inputs. A cache saves time only when the build is slow. It is also one more thing that can serve stale bytes. §13 is a settled decision, so a change to it needs a new ADR rather than an edit to ADR 0001.

In M1, measured for #99, calibration and the light tank make 14 sheets. A full build takes 73.4, 73.6, and 74.0 s on a quiet developer machine, with RelWithDebInfo on one core. The hull's 58 parts cost about 60 s of that, because every ray is tested against every part.

## Decision

CI builds the assets from scratch on every run, with no cache, until a full asset build passes 2 minutes. The `assets` CI job, added in #99, then builds a second time and fails if any byte differs, which proves the determinism that ADR 0001 requires.

## Consequences

- No cache key can go stale, and every CI run proves the build is deterministic.
- **When the build passes 2 minutes,** first run the sheets in parallel in `tools/assets/build.sh`. Each sheet is independent, so the bytes don't change. Add the cache from ADR 0001 only if that isn't enough, and record it in a new ADR.
- `docs/BRIEF.md` §13 still describes the cache. It should point to this ADR when the brief is next updated.
