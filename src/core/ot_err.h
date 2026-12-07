/* Clang accepts `(void)f();` on an OT_MUST_USE function; GCC and tools/lint/c_rules.py reject it.
 * Add a value in the PR that first returns it. */
#ifndef OT_ERR_H
#define OT_ERR_H

#if defined(__GNUC__) || defined(__clang__)
#define OT_MUST_USE __attribute__((warn_unused_result))
#else
#error "OT_MUST_USE needs GCC or Clang (docs/decisions/0003-windows-compiler-clang-cl.md)"
#endif

typedef enum ot_err {
	OT_OK = 0,
	OT_ERR_ARGS,
	OT_ERR_PLATFORM,
	OT_ERR_TBL_SYNTAX,
	OT_ERR_TBL_NUL,
	OT_ERR_TBL_CR,
	OT_ERR_TBL_NO_SECTION,
	OT_ERR_TBL_DUPLICATE_SECTION,
	OT_ERR_TBL_DUPLICATE_KEY,
	OT_ERR_TBL_FULL,
	OT_ERR_TBL_VALUE,
	OT_ERR_TBL_RANGE,
	OT_ERR_MODEL_UNKNOWN_SECTION,
	OT_ERR_MODEL_SECTION_NAME,
	OT_ERR_MODEL_UNKNOWN_KEY,
	OT_ERR_MODEL_MISSING_KEY,
	OT_ERR_MODEL_VERSION,
	OT_ERR_MODEL_NO_MODEL_SECTION,
	OT_ERR_MODEL_FULL,
	OT_ERR_MODEL_UNKNOWN_POINT_KIND,
	OT_ERR_MODEL_RANGE,
	OT_ERR_MODEL_KEY_NOT_ALLOWED,
	OT_ERR_MODEL_UNKNOWN_PATTERN,
	OT_ERR_MODEL_FIRE_CAMO,
	OT_ERR_MODEL_NO_PARTS,
	OT_ERR_MODEL_UNKNOWN_SHAPE,
	OT_ERR_MODEL_UNKNOWN_MATERIAL,
	OT_ERR_MODEL_TRANSFORM,
} ot_err;

_Static_assert(OT_OK == 0, "OT_OK must be 0 so that `if (err)` means failure");

const char *ot_err_str(ot_err err);

#endif
