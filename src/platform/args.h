#ifndef PLAT_ARGS_H
#define PLAT_ARGS_H

#include <stdint.h>

#include "core/ot_err.h"

enum { PLAT_RUN_UNTIL_QUIT = 0 };

typedef struct plat_args {
	uint32_t max_frames;
} plat_args;

/* Accepts only --max-frames N, N from 1 to UINT32_MAX. Writes *out only on OT_OK. */
OT_MUST_USE ot_err plat_args_parse(int argc, const char *const *argv, plat_args *out);

#endif
