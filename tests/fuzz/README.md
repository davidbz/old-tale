# Fuzz targets

Every parser of outside input has a libFuzzer target here, with a committed seed corpus (`docs/BRIEF.md` §9.5).

## Add a target

1. Write `tests/fuzz/<name>_fuzz.c` that defines `LLVMFuzzerTestOneInput`. Make it check the parser's contract, not only that nothing crashes. `args_fuzz.c` is the example.
2. Add seed inputs to `tests/fuzz/corpus/<name>/`: a few valid inputs and a few invalid ones.
3. Register it in `tests/fuzz/CMakeLists.txt`: `ot_add_fuzz_target(<name> <name>_fuzz.c LIBS <library>)`.

`ctest` then replays the corpus on every OS, and `.github/scripts/run-fuzzers.sh` fuzzes the target in CI: 60 seconds on every PR, and 30 minutes every night in a job of its own. The nightly finds its targets with `.github/scripts/fuzz-targets.sh`, so a new corpus folder is all it needs.

## Run it locally

```
cmake --preset fuzz && cmake --build --preset fuzz
.github/scripts/run-fuzzers.sh 60        # every target
.github/scripts/run-fuzzers.sh 60 map    # one target
```

## When the fuzzer finds a crash

CI uploads the input as the `fuzz-crashes` artifact on a PR, or `fuzz-crashes-<name>` at night; a local run leaves it in `build/fuzz/artifacts/<name>/`.

1. Copy the input into `tests/fuzz/corpus/<name>/` under a name that says what it does.
2. Fix the bug in the same PR.

From then on, `ctest` replays the input on every OS, so the crash stays a regression test. Never delete a corpus file to make a test pass (`.claude/rules/testing.md`).
