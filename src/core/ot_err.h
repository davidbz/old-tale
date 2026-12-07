/* Clang accepts `(void)f();` on an OT_MUST_USE function; GCC and tools/lint/c_rules.py reject it.
 * Add a value in the PR that first returns it. */
#ifndef OT_ERR_H
#define OT_ERR_H

#if defined(__GNUC__) || defined(__clang__)
#define OT_MUST_USE __attribute__((warn_unused_result))
#else
#error "OT_MUST_USE needs GCC or Clang (docs/decisions/0003-windows-compiler-clang-cl.md)"
#endif

#define OT_ERR_LIST(X) \
	X(OT_OK) \
	X(OT_ERR_ARGS) \
	X(OT_ERR_PLATFORM) \
	X(OT_ERR_TBL_SYNTAX) \
	X(OT_ERR_TBL_NUL) \
	X(OT_ERR_TBL_CR) \
	X(OT_ERR_TBL_NO_SECTION) \
	X(OT_ERR_TBL_DUPLICATE_SECTION) \
	X(OT_ERR_TBL_DUPLICATE_KEY) \
	X(OT_ERR_TBL_FULL) \
	X(OT_ERR_TBL_VALUE) \
	X(OT_ERR_TBL_RANGE) \
	X(OT_ERR_MODEL_UNKNOWN_SECTION) \
	X(OT_ERR_MODEL_SECTION_NAME) \
	X(OT_ERR_MODEL_UNKNOWN_KEY) \
	X(OT_ERR_MODEL_MISSING_KEY) \
	X(OT_ERR_MODEL_VERSION) \
	X(OT_ERR_MODEL_NO_MODEL_SECTION) \
	X(OT_ERR_MODEL_FULL) \
	X(OT_ERR_MODEL_UNKNOWN_POINT_KIND) \
	X(OT_ERR_MODEL_RANGE) \
	X(OT_ERR_MODEL_KEY_NOT_ALLOWED) \
	X(OT_ERR_MODEL_UNKNOWN_PATTERN) \
	X(OT_ERR_MODEL_FIRE_CAMO) \
	X(OT_ERR_MODEL_NO_PARTS) \
	X(OT_ERR_MODEL_UNKNOWN_SHAPE) \
	X(OT_ERR_MODEL_UNKNOWN_MATERIAL) \
	X(OT_ERR_MODEL_TRANSFORM) \
	X(OT_ERR_PALETTE_UNKNOWN_SECTION) \
	X(OT_ERR_PALETTE_SECTION_NAME) \
	X(OT_ERR_PALETTE_UNKNOWN_KEY) \
	X(OT_ERR_PALETTE_MISSING_KEY) \
	X(OT_ERR_PALETTE_VERSION) \
	X(OT_ERR_PALETTE_NO_PALETTE_SECTION) \
	X(OT_ERR_PALETTE_FULL) \
	X(OT_ERR_PALETTE_COLOR)

#define OT_ERR_ENUMERATOR(name) name,
typedef enum ot_err { OT_ERR_LIST(OT_ERR_ENUMERATOR) } ot_err;
#undef OT_ERR_ENUMERATOR

_Static_assert(OT_OK == 0, "OT_OK must be 0 so that `if (err)` means failure");

const char *ot_err_str(ot_err err);

#endif
