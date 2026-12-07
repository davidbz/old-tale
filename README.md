# Old Tale

A skirmish-only real-time tactics game. Two nameless sides fight over the ruins of rural Europe in the rain, with WW2 tanks, half-tracks, infantry, guns, and propeller fighters.

It is written in C17 with our own engine on SDL3. Sprites are built from Python models and rendered by our own ray tracer, with no 3D software involved.

## Status

The project is built in milestones (`docs/BRIEF.md` §11).

- **M0, bootstrap: done.** The CMake build, CI on Linux, Windows, and macOS, every lint and analyzer, sanitizers, fuzzing, coverage, and the guardrail check are in place. CI-built sandbox binaries open a window.
- **M1, asset pipeline: in progress.** The goal is a light tank in every damage state, visible in an HTML gallery.
  - **Done:**
    - the text-table parser and its value types;
    - the sprite tracer's model loader, ray intersection, palette loader, and indexed PNG output;
    - the Python model library and the light tank's models;
    - the gallery's readers, pages, and controls;
    - the golden-image diff page.
  - **Still to come:**
    - the tracer's camera, lighting, materials, shading and dither, sprite sheets with their metadata, and command line;
    - the golden images;
    - the `assets` build and its CI job;
    - the gallery on GitHub Pages, for `main` and each PR.
  - Design: [`docs/design/M01-asset-pipeline.md`](docs/design/M01-asset-pipeline.md).

## Build and test

You need Clang 23, GCC, CMake 3.28 or later, Ninja, and Python 3.12 or later. [`docs/ENGINEERING.md`](docs/ENGINEERING.md) lists every tool, including `gh stack` and the pinned lint versions.

```sh
cmake --preset dev && cmake --build --preset dev   # build
ctest --preset dev                                 # tests
build/dev/src/old-tale-sandbox                     # open the sandbox window
tools/gate.sh                                      # every Linux check CI runs but the guardrail check
```

The first build downloads and compiles SDL3, which takes a few minutes.

## Where things are

| Path | What |
|---|---|
| `src/core/` | the error type `ot_err`, string views, and the text-table parser |
| `src/platform/` | the SDL3 window and the sandbox's command line |
| `tools/spritetracer/` | the sprite tracer, in C |
| `tools/assets/` | the Python model library, the models, and the gallery generator |
| `data/` | text tables, starting with the master palette |
| `tests/` | unit tests, compile-fail tests, and fuzz targets with their seed corpora |
| `docs/` | the brief, design notes, decisions, retros, art direction, and file formats |

## Documents

- **Design and requirements:** [`docs/BRIEF.md`](docs/BRIEF.md)
- **How to build, test, and land a change:** [`docs/ENGINEERING.md`](docs/ENGINEERING.md)
- **Art direction:** [`docs/art-direction.md`](docs/art-direction.md)
- **Asset file formats:** [`docs/asset-formats.md`](docs/asset-formats.md)
- **Architecture decisions:** [`docs/decisions/`](docs/decisions/)
- **Milestone retros:** [`docs/retros/`](docs/retros/)
- **Rules for contributors and agents:** [`AGENTS.md`](AGENTS.md), plus [`CLAUDE.md`](CLAUDE.md) and `.claude/` for Claude Code
- **One-time repository setup:** [`docs/github-setup.md`](docs/github-setup.md)

## Licensing

- **Code is MIT** ([LICENSE](LICENSE)). That includes every source file in any language: the game, the engine, the sprite tracer, the Python models and tools, and the gallery's HTML and JavaScript.
- **Our own art is CC BY 4.0** ([LICENSE-ASSETS](LICENSE-ASSETS)). That covers what the asset pipeline renders: sprite sheets, their metadata, and the images in the gallery. They are built in CI and never committed (ADR 0001). The only images committed will be the small golden test images in `tests/golden/`.
- **Third-party code and assets** keep their own licenses, listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
