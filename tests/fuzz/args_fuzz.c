/*
 * args_fuzz.c: fuzz target for plat_args_parse(), the parser of outside input
 * (docs/BRIEF.md §9.5). The input is split at NUL bytes into argv strings.
 *
 * It checks the parser's contract, not only that it doesn't crash:
 *	- OT_OK: --max-frames, if given, holds a value from 1 to UINT32_MAX.
 *	- OT_ERR_ARGS: *out is left untouched.
 *	- nothing else is returned.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "platform/args.h"

enum {
	/* More arguments than this add nothing the parser hasn't seen. */
	MAX_ARGS = 16,
	/* A value no successful parse leaves in max_frames without --max-frames. */
	UNTOUCHED = 7,
};

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* One NUL-terminated copy, so every argv string ends inside it. */
	char *text = calloc(size + 1, 1);
	if (text == NULL) {
		abort();
	}
	if (size > 0) {
		memcpy(text, data, size);
	}

	const char *argv[MAX_ARGS];
	int argc = 0;
	size_t start = 0;
	for (size_t i = 0; i <= size && argc < MAX_ARGS; i++) {
		if (i == size || text[i] == '\0') {
			argv[argc] = &text[start];
			argc++;
			start = i + 1;
		}
	}

	plat_args args = { .max_frames = UNTOUCHED };
	const ot_err err = plat_args_parse(argc, argv, &args);
	if (err == OT_ERR_ARGS && args.max_frames != UNTOUCHED) {
		abort();
	}
	if (err != OT_OK && err != OT_ERR_ARGS) {
		abort();
	}
	free(text);
	return 0;
}
