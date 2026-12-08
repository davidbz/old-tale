# 0002: SDL3 is fetched by CMake from one pinned release

- **Status:** accepted
- **Date (UTC):** 2026-12-06
- **Source:** `docs/design/M00-bootstrap.md`

## Context

SDL3 is the platform layer (§4.1). It must be the same version on Linux, Windows, and macOS. Ubuntu 24.04, the CI runner, has no SDL3 package. Arch Linux, the owner's machine, has one, but it updates whenever Arch does. §9.5 asks for pinned third-party code with recorded checksums.

## Decision

`cmake/sdl3.cmake` fetches the SDL3 3.4.22 release tarball with `FetchContent`, checks it against its SHA-256 hash, and builds it as a static library on every OS. It uses the `SYSTEM` option, so the project's warning set doesn't apply to SDL's headers. SDL's own tests, examples, test library, and install rules are turned off. The version and hash are recorded in `third_party/VERSIONS.md`.

## Consequences

- Every OS builds the same SDL3 version, and a changed or corrupt tarball fails the configure step.
- The system `sdl3` package is never used.
- A fresh build compiles SDL3, which takes about 30 seconds on the owner's machine. CI pays that cost on every build job.
- Linux builds need the X11, Wayland, and audio development packages. CI installs them, and `docs/ENGINEERING.md` will list them.
- A version bump is a PR that changes `cmake/sdl3.cmake`, `third_party/VERSIONS.md`, and `third_party/licenses/SDL3-<version>.txt` together. The configure step fails if the license file for the pinned version is missing.
- The shipped notices come from that committed license file. The build never reads SDL3's source (`AGENTS.md`: third-party code is a black box).
- Amended by ADR 0016: CI builds SDL3 once per preset into a cached prefix, and the pin moved to `cmake/sdl3/pin.cmake`.
