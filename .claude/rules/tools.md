---
paths:
  - "tools/**"
---

# Tools

- Python is for **offline** asset authoring and dev scripts only. The game never runs Python.
- Python code must pass `ruff` (committed config) and `mypy --strict`, with type hints on everything. Shell scripts must pass `shellcheck`.
- Asset generation is **deterministic**: every procedural texture and variation is seeded, and the same inputs produce byte-identical sprite sheets.
- Models are built from primitives (box, cylinder, ellipsoid, wedge) with named parts: hull, turret, barrel, wheels or tracks. Damage states are model variants, and their fire and smoke emitter points are exported in the metadata.
- The sprite tracer (`tools/spritetracer/`) is C and follows the C rules. It renders 32 directions for every animation frame and damage state, and direction 0 alone for a ground tile (ADR 0016).
- Every asset follows `docs/art-direction.md`: 2:1 dimetric camera, a single sun direction, 64×32 tiles, the master palette, and colorblind-safe faction colors.
- Fail fast here too: a bad model file is an error, not a skipped asset.
- No narrating comments or long docstrings: names and small functions carry the meaning. Keep a comment only for a reason the code can't show.
- No magic numbers: a module-level `UPPER_CASE` constant in Python, a named variable at the top of a shell script. ruff's `PLR2004` catches magic comparisons.
