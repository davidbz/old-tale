#ifndef PLAT_ARGS_H
#define PLAT_ARGS_H

#include <stdint.h>

#include "core/ot_err.h"

enum { PLAT_RUN_UNTIL_QUIT = 0 };

/* map, assets, and data point into argv, and are NULL without a map. */
typedef struct plat_args {
	uint32_t max_frames;
	const char *map;
	const char *assets;
	const char *data;
} plat_args;

/* Accepts --max-frames N, N from 1 to UINT32_MAX, and --map NAME, which needs --assets DIR and --data DIR. Each flag
 * comes at most once, and no value is empty or starts with --. Writes *out only on OT_OK. */
OT_MUST_USE ot_err plat_args_parse(int argc, const char *const *argv, plat_args *out);

#endif
