/*
 * fuzz_target.h: the entry point every fuzz target defines. libFuzzer and
 * tests/fuzz/replay_main.c call it by this fixed name, which is why it has no
 * module prefix (tools/lint/prefixes.py and .clang-tidy allow this one name).
 */
#ifndef OT_FUZZ_TARGET_H
#define OT_FUZZ_TARGET_H

#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#endif
