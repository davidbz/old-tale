/*
 * args_fuzz.c: fuzz target for plat_args_parse(), the parser of outside input
 * (docs/BRIEF.md §9.5). The input is split at NUL bytes into argv strings.
 *
 * It checks the parser's contract, not only that it doesn't crash:
 *	- OT_OK: without --max-frames, max_frames is 0. With it, max_frames
 *	  printed back in decimal is exactly the argument that followed it, so
 *	  the value is in range and was written without sign or leading zeros.
 *	- OT_ERR_ARGS: *out is left untouched, whatever value it held.
 *	- nothing else is returned.
 * A failed check prints what it saw, then aborts.
 */
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "fuzz_target.h"
#include "platform/args.h"

enum {
	/* More arguments than this add nothing the parser hasn't seen. */
	MAX_ARGS = 16,
	/* Two different starting values for *out: a parser that writes on the
	 * error path can match one of them by chance, but not both. */
	SENTINEL_A = 7,
	SENTINEL_B = 0x5a5a5a5a,
	/* UINT32_MAX printed in decimal is 10 digits, plus the NUL. */
	U32_TEXT = 11,
};

static void fail(const char *check, ot_err err, uint32_t max_frames)
{
	(void)fprintf(stderr, "args_fuzz: %s (returned %s, max_frames %" PRIu32 ")\n", check,
		ot_err_str(err), max_frames);
	abort();
}

/* Returns the argument that follows --max-frames, or NULL when there is none. */
static const char *max_frames_text(int argc, const char *const *argv)
{
	for (int i = 1; i + 1 < argc; i++) {
		if (strcmp(argv[i], "--max-frames") == 0) {
			return argv[i + 1];
		}
	}
	return NULL;
}

static void check_success(int argc, const char *const *argv, uint32_t max_frames)
{
	const char *text = max_frames_text(argc, argv);
	if (text == NULL) {
		if (max_frames != 0) {
			fail("OT_OK without --max-frames must leave max_frames 0", OT_OK, max_frames);
		}
		return;
	}
	char printed[U32_TEXT];
	(void)snprintf(printed, sizeof(printed), "%" PRIu32, max_frames);
	if (max_frames == 0 || strcmp(printed, text) != 0) {
		fail("OT_OK must give back exactly the --max-frames value", OT_OK, max_frames);
	}
}

static void check_parse(int argc, const char *const *argv, uint32_t sentinel)
{
	plat_args args = { .max_frames = sentinel };
	const ot_err err = plat_args_parse(argc, argv, &args);
	if (err == OT_OK) {
		check_success(argc, argv, args.max_frames);
		return;
	}
	if (err != OT_ERR_ARGS) {
		fail("the parser returns only OT_OK or OT_ERR_ARGS", err, args.max_frames);
	}
	if (args.max_frames != sentinel) {
		fail("OT_ERR_ARGS must leave *out untouched", err, args.max_frames);
	}
}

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

	check_parse(argc, argv, SENTINEL_A);
	check_parse(argc, argv, SENTINEL_B);
	free(text);
	return 0;
}
