/* libFuzzer calls this fixed name, so it has no module prefix (ADR 0006). */
#ifndef OT_FUZZ_TARGET_H
#define OT_FUZZ_TARGET_H

#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#endif
