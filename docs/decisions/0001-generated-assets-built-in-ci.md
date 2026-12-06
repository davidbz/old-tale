# 0001: Generated assets are built in CI, not committed

- **Status:** accepted
- **Date (UTC):** 2026-12-06
- **Source:** `docs/BRIEF.md` §10 and §13

## Context

The asset pipeline (§5) turns Python model files into sprite sheets and metadata. Sprite sheets are large binary files, and every model change rewrites them. §10 asks M0 to choose between committing them with Git LFS and always building them in CI.

## Decision

Generated assets are built in CI and are never committed. CI caches them by a hash of their inputs: the model sources and the sprite tracer version. Only the small golden test images in `tests/golden/` are committed. The repository does not use Git LFS.

## Consequences

- The repository stays small, and its history has no binary churn.
- The pipeline must be deterministic, so a cache hit and a fresh build give the same bytes. The golden-image test catches nondeterminism in the sprites it renders. A byte comparison of a fresh build against the cache proves it fully.
- A fresh clone has to run `cmake --build build --target assets` before the sandbox shows any sprites.
