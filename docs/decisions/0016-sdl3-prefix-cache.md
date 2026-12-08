# 0016: CI builds SDL3 once per preset and caches the installed prefix

- **Status:** accepted
- **Date (UTC):** 2026-12-08
- **Source:** the owner's request in chat. It amends ADR 0002 and doesn't reverse it.

## Context

ADR 0002 builds SDL3 from its pinned tarball in every configure. CI pays for that in every job that configures C: lint, sanitizers, coverage, fuzz-short, assets, the four builds, nightly fuzz-long, and the pages build. In run 48088651381, the build steps took 51 to 78 s per job and 123 s in assets, SDL3 included. Linux jobs also install about 85 X11, Wayland, and audio development packages only so that SDL3 can build. Those come from an Ubuntu mirror slow enough to time jobs out (#131).

Our own code is 51 C files. On the owner's 16-core machine, a fresh `linux-clang` configure and build takes 26.1 s with SDL3 and 0.8 s against an installed SDL3.

## Decision

- **One pin.** `cmake/sdl3/pin.cmake` holds SDL3's version, SHA-256, and build options. Both paths below read it.
- **A prefix build.** `cmake -DPRESET=<preset> -DPREFIX=<dir> -P cmake/sdl3/install.cmake` builds that SDL3 and installs it into `<dir>`. It configures the small project in `cmake/sdl3/`. That project's presets file includes the root one, so CMake resolves the preset's compiler, build type, and generator the same way the main configure does. Both projects read `cmake/c_settings.cmake`: the C standard, the `assert` kept in RelWithDebInfo, and the static MSVC runtime. Our warnings and sanitizers stay per target, so SDL3 gets none of them, as before. The script installs into a staging folder and renames it, so the prefix exists only when it is complete, and a second run returns at once.
- **The consumer.** When `OT_SDL3_PREFIX` is set, `cmake/sdl3.cmake` runs `find_package(SDL3 CONFIG REQUIRED)` on that prefix only. It fails if the prefix's version isn't the pinned one. SDL3 installs its headers as non-system, so the configure marks them `SYSTEM`, as the fetch's `SYSTEM` option does, and our warning set and linters skip them. The cache variable's default is the environment variable of the same name, so CI jobs reach the configure inside `tools/lint/` scripts too. When it is empty, the configure fetches and builds SDL3 as ADR 0002 says. Local development doesn't change.
- **The CI cache, defined once.** Each job that configures C calls the composite action `.github/actions/sdl3-prefix` with its preset. The action is the only place that names the prefix's path, its cache key, and its build: no workflow repeats them, so the jobs and the seed below can't compute different keys for the same preset and toolchain. It restores the prefix with `actions/cache`, sets `OT_SDL3_PREFIX` for later steps, and on a miss installs what SDL3's build needs and builds the prefix. On Windows, its build step sets up the MSVC environment itself, so the job's own build step stays as it was.
- **The key** is the OS, the architecture, the preset, the runner image (`ImageOS` and `ImageVersion`), the compiler, and a hash of `CMakePresets.json`, `cmake/c_settings.cmake`, `cmake/sdl3/`, the action itself, and `install-linux-build-deps.sh`. SDL3's configure turns features on by which development packages are installed, so the package list shapes the binary. The compiler is the resolved path of the preset's C compiler on `PATH`, such as `/usr/lib/llvm-23/bin/clang-23` once the lint job has put the pinned LLVM first. A job whose toolchain differs from the seed's then misses, where it would otherwise restore a prefix that another compiler built. On Windows the compiler comes from the MSVC environment, which the image version pins. On a cache hit, `install-linux-build-deps.sh` installs only Ninja.
- **The seed.** `cache-seed.yml` runs on every push to `main`, daily, and by hand, and its job runs only on `main`. A dispatch on another branch would save a prefix that a PR stacked on that branch could restore. Its matrix holds every preset that a `ci.yml` job builds a prefix for, on that job's OS, with the pinned LLVM where that job has it, and calls the same action. A run that hits only restores. The daily run builds the new prefixes after a runner image update, before most PRs miss them.

## Why not SDL's official binaries

SDL publishes no Linux build, and its Windows and macOS builds are shared libraries. ADR 0002 builds the same version, statically, on every OS. The official binaries would break both halves of that.

## The cache-poisoning boundary

A pull request's run reads its own cache entries and `main`'s, and writes only its own. Nothing a PR writes reaches `main` or another PR ([GitHub's cache restrictions](https://docs.github.com/en/actions/reference/workflows-and-actions/dependency-caching)). `main`'s entries come only from `cache-seed.yml`, `pages.yml`, and `nightly.yml`, which run `main`'s code. The action lives in the repository, so a PR can change it, but only `ci.yml`'s jobs call it, and they run the PR's code anyway. Inside one PR, a job that restores a prefix already builds and runs that PR's code, so a forged prefix gives it nothing new.

`guardrails.yml` gets no cache and never calls the action. Its jobs run the base branch's scripts so that a PR can't change what they run, and a cache that the PR can write would undo that. They keep building SDL3 from the tarball, whose SHA-256 the configure checks.

## Consequences

- A cache hit skips SDL3's build and its development packages. A miss builds SDL3 as before, then saves it.
- The apt cache from #131 must hold the full package list for the jobs that miss. On a hit, the install script reads that cache if it was restored but never creates it, so a hit never saves an apt entry. The seed's Linux jobs therefore run the full install before the action, with the same apt key as `ci.yml`, so `main` gets the week's apt entry from the week's first seed run.
- A PR's first run hits for every preset unless the PR changes a file the key hashes, or the runner image changed since the last seed. Then that PR builds SDL3 once, and its later pushes hit.
- The matrix in `cache-seed.yml` must list each preset and toolchain that `ci.yml` uses. A preset missing from it, or a different toolchain, costs a miss, never a wrong prefix.
- A new runner image, a presets change, or an edit to `cmake/sdl3/`, `cmake/c_settings.cmake`, the action, or `install-linux-build-deps.sh` starts new entries. So does a new LLVM major version, which changes the compiler's path. A minor LLVM 23 update from apt.llvm.org doesn't, and C's ABI doesn't change across one.
- A version bump changes `cmake/sdl3/pin.cmake` instead of `cmake/sdl3.cmake`.
