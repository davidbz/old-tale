#include "platform/args.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"

enum {
	DECIMAL_BASE = 10,
	/* UINT32_MAX, 4294967295, has 10 digits. */
	U32_MAX_DIGITS = 10,
};

/* Parses a decimal integer from 1 to UINT32_MAX. No sign, no spaces, no
 * leading zeros, and nothing after the digits. */
static OT_MUST_USE ot_err parse_u32(const char *text, uint32_t *out)
{
	const size_t len = strlen(text);
	if (len == 0 || len > U32_MAX_DIGITS || text[0] == '0') {
		return OT_ERR_ARGS;
	}
	uint64_t value = 0;
	for (size_t i = 0; i < len; i++) {
		if (text[i] < '0' || text[i] > '9') {
			return OT_ERR_ARGS;
		}
		value = (value * DECIMAL_BASE) + (uint64_t)(text[i] - '0');
	}
	if (value > UINT32_MAX) {
		return OT_ERR_ARGS;
	}
	*out = (uint32_t)value;
	return OT_OK;
}

ot_err plat_args_parse(int argc, const char *const *argv, plat_args *out)
{
	plat_args args = { .max_frames = 0 };
	bool seen_max_frames = false;
	for (int i = 1; i < argc; i++) {
		assert(argv[i] != NULL);
		if (strcmp(argv[i], "--max-frames") != 0) {
			return OT_ERR_ARGS;
		}
		if (seen_max_frames || i + 1 >= argc) {
			return OT_ERR_ARGS;
		}
		i++;
		const ot_err err = parse_u32(argv[i], &args.max_frames);
		if (err != OT_OK) {
			return err;
		}
		seen_max_frames = true;
	}
	*out = args;
	return OT_OK;
}
