/*
 * args.h: command-line parsing for old-tale-sandbox.
 *
 * The command line is outside input, so the parser validates everything and
 * fails on anything it doesn't know (docs/BRIEF.md §9.2).
 */
#ifndef PLAT_ARGS_H
#define PLAT_ARGS_H

#include <stdint.h>

#include "core/ot_err.h"

typedef struct plat_args {
	/* Exit with code 0 after this many frames. 0 means run until quit. */
	uint32_t max_frames;
} plat_args;

/* Parses argv[1..argc-1] into *out. Accepted flags:
 *	--max-frames N	N is a decimal integer from 1 to UINT32_MAX.
 * Returns OT_ERR_ARGS for an unknown flag, a missing value, a repeated flag,
 * or a value that is not a number in range. *out is written only on OT_OK.
 * argv[0..argc-1] must be non-NULL, NUL-terminated strings, as C guarantees
 * for the argv that main() receives. */
OT_MUST_USE ot_err plat_args_parse(int argc, const char *const *argv, plat_args *out);

#endif
