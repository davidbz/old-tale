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
	MAX_ARGS = 16,
	/* Two different starting values for *out: a parser that writes on the
	 * error path can match one of them by chance, but not both. */
	SENTINEL_A = 7,
	SENTINEL_B = 0x5a5a5a5a,
	U32_MAX_DIGITS = 10,
	U32_TEXT_SIZE = U32_MAX_DIGITS + 1,
	FLAG_AND_VALUE = 2,
};

static void fail(const char *check, ot_err err, uint32_t max_frames)
{
	(void)fprintf(stderr, "args_fuzz: %s (returned %s, max_frames %" PRIu32 ")\n", check, ot_err_str(err), max_frames);
	abort();
}

static const char k_sentinel_text[] = "sentinel";
static const char k_flag_prefix[] = "--";

/* A parse that succeeds read argv as flag and value pairs. */
static const char *value_of(int argc, const char *const *argv, const char *flag)
{
	for (int i = 1; i + 1 < argc; i += FLAG_AND_VALUE) {
		if (strcmp(argv[i], flag) == 0) {
			return argv[i + 1];
		}
	}
	return NULL;
}

static void check_max_frames(const char *text, uint32_t max_frames)
{
	if (text == NULL) {
		if (max_frames != 0) {
			fail("OT_OK without --max-frames must leave max_frames 0", OT_OK, max_frames);
		}
		return;
	}
	char printed[U32_TEXT_SIZE];
	(void)snprintf(printed, sizeof(printed), "%" PRIu32, max_frames);
	if (max_frames == 0 || strcmp(printed, text) != 0) {
		fail("OT_OK must give back exactly the --max-frames value", OT_OK, max_frames);
	}
}

static void check_success(int argc, const char *const *argv, const plat_args *args)
{
	check_max_frames(value_of(argc, argv, "--max-frames"), args->max_frames);
	if (args->map != value_of(argc, argv, "--map") || args->assets != value_of(argc, argv, "--assets") ||
		args->data != value_of(argc, argv, "--data")) {
		fail("OT_OK must point map, assets, and data at their values", OT_OK, args->max_frames);
	}
	const char *const texts[] = { args->map, args->assets, args->data };
	for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
		if (texts[i] != NULL && strncmp(texts[i], k_flag_prefix, sizeof(k_flag_prefix) - 1) == 0) {
			fail("OT_OK must reject a flag as a map, assets, or data value", OT_OK, args->max_frames);
		}
	}
	if (args->map != NULL && (args->assets == NULL || args->data == NULL)) {
		fail("OT_OK with --map must give assets and data", OT_OK, args->max_frames);
	}
	if (args->map == NULL && (args->assets != NULL || args->data != NULL)) {
		fail("OT_OK without --map must give no assets or data", OT_OK, args->max_frames);
	}
}

static void check_parse(int argc, const char *const *argv, uint32_t sentinel)
{
	plat_args args = { .max_frames = sentinel, .map = k_sentinel_text };
	const ot_err err = plat_args_parse(argc, argv, &args);
	if (err == OT_OK) {
		check_success(argc, argv, &args);
		return;
	}
	if (err != OT_ERR_ARGS) {
		fail("the parser returns only OT_OK or OT_ERR_ARGS", err, args.max_frames);
	}
	if (args.max_frames != sentinel || args.map != k_sentinel_text) {
		fail("OT_ERR_ARGS must leave *out untouched", err, args.max_frames);
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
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
