#include "platform/args.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"

enum {
	DECIMAL_BASE = 10,
	U32_MAX_DIGITS = 10,
	FLAG_AND_VALUE = 2,
};

static const char k_flag_prefix[] = "--";

static OT_MUST_USE ot_err parse_positive_u32(const char *text, uint32_t *out)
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

static OT_MUST_USE ot_err take_text(const char *value, const char **slot)
{
	if (*slot != NULL || value[0] == '\0' || strncmp(value, k_flag_prefix, sizeof(k_flag_prefix) - 1) == 0) {
		return OT_ERR_ARGS;
	}
	*slot = value;
	return OT_OK;
}

static OT_MUST_USE ot_err take_flag(const char *flag, const char *value, plat_args *args, bool *seen_max_frames)
{
	if (strcmp(flag, "--map") == 0) {
		return take_text(value, &args->map);
	}
	if (strcmp(flag, "--assets") == 0) {
		return take_text(value, &args->assets);
	}
	if (strcmp(flag, "--data") == 0) {
		return take_text(value, &args->data);
	}
	if (strcmp(flag, "--max-frames") != 0 || *seen_max_frames) {
		return OT_ERR_ARGS;
	}
	*seen_max_frames = true;
	return parse_positive_u32(value, &args->max_frames);
}

ot_err plat_args_parse(int argc, const char *const *argv, plat_args *out)
{
	plat_args args = { .max_frames = PLAT_RUN_UNTIL_QUIT, .map = NULL, .assets = NULL, .data = NULL };
	bool seen_max_frames = false;
	for (int i = 1; i < argc; i += FLAG_AND_VALUE) {
		assert(argv[i] != NULL);
		if (i + 1 >= argc) {
			return OT_ERR_ARGS;
		}
		const ot_err err = take_flag(argv[i], argv[i + 1], &args, &seen_max_frames);
		if (err != OT_OK) {
			return err;
		}
	}
	if (args.map != NULL && (args.assets == NULL || args.data == NULL)) {
		return OT_ERR_ARGS;
	}
	if (args.map == NULL && (args.assets != NULL || args.data != NULL)) {
		return OT_ERR_ARGS;
	}
	*out = args;
	return OT_OK;
}
