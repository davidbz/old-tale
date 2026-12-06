/*
 * ot_err.h: the project's one error type (docs/BRIEF.md §9.2).
 *
 * Every function that can fail returns ot_err and is marked OT_MUST_USE.
 * Results go through out-parameters. A caller checks the result at once:
 *
 *	ot_err err = plat_args_parse(argc, argv, &args);
 *	if (err != OT_OK) {
 *		return err;
 *	}
 *
 * A value is added in the PR that first returns it.
 */
#ifndef OT_ERR_H
#define OT_ERR_H

#if defined(__GNUC__) || defined(__clang__)
#define OT_MUST_USE __attribute__((warn_unused_result))
#else
#error "OT_MUST_USE needs GCC or Clang (docs/decisions/0003-windows-compiler-clang-cl.md)"
#endif

typedef enum ot_err {
	OT_OK = 0,
	OT_ERR_COUNT
} ot_err;

/* Returns a static, human-readable name for err, such as "OT_OK".
 * err must be a valid ot_err value. */
const char *ot_err_str(ot_err err);

#endif
