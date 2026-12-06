# Old Tale

A skirmish-only real-time tactics game. Two nameless sides fight over the ruins of rural Europe in the rain, with WW2 tanks, half-tracks, infantry, guns, and propeller fighters.

It is written in C17 with our own engine on SDL3. Sprites are generated procedurally and rendered by our own ray tracer; no 3D software is involved.

- **Design and requirements:** [docs/BRIEF.md](docs/BRIEF.md)
- **Rules for contributors and agents:** [AGENTS.md](AGENTS.md), plus [CLAUDE.md](CLAUDE.md) and `.claude/` for Claude Code
- **One-time repository setup:** [docs/github-setup.md](docs/github-setup.md)

Status: pre-M0. Nothing to build yet.

## Licensing

- **Code is MIT** ([LICENSE](LICENSE)). That includes every source file in any language: the game, the engine, the asset pipeline, the Python model scripts, the gallery generator, and its HTML and JavaScript templates.
- **Our own art is CC BY 4.0** ([LICENSE-ASSETS](LICENSE-ASSETS)). That covers the images the asset pipeline renders: sprite sheets, their metadata, the images in the gallery, and any hand-made art. M1 fixes where these files live and updates this list.
- **Third-party code and assets** keep their own licenses, listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
