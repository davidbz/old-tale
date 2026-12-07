#include <stddef.h>
#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"

typedef struct named_err {
	ot_err err;
	const char *name;
} named_err;

static const named_err k_names[] = {
	{ OT_OK, "OT_OK" },
	{ OT_ERR_ARGS, "OT_ERR_ARGS" },
	{ OT_ERR_PLATFORM, "OT_ERR_PLATFORM" },
	{ OT_ERR_TBL_SYNTAX, "OT_ERR_TBL_SYNTAX" },
	{ OT_ERR_TBL_NUL, "OT_ERR_TBL_NUL" },
	{ OT_ERR_TBL_CR, "OT_ERR_TBL_CR" },
	{ OT_ERR_TBL_NO_SECTION, "OT_ERR_TBL_NO_SECTION" },
	{ OT_ERR_TBL_DUPLICATE_SECTION, "OT_ERR_TBL_DUPLICATE_SECTION" },
	{ OT_ERR_TBL_DUPLICATE_KEY, "OT_ERR_TBL_DUPLICATE_KEY" },
	{ OT_ERR_TBL_FULL, "OT_ERR_TBL_FULL" },
	{ OT_ERR_TBL_VALUE, "OT_ERR_TBL_VALUE" },
	{ OT_ERR_TBL_RANGE, "OT_ERR_TBL_RANGE" },
	{ OT_ERR_MODEL_UNKNOWN_SECTION, "OT_ERR_MODEL_UNKNOWN_SECTION" },
	{ OT_ERR_MODEL_SECTION_NAME, "OT_ERR_MODEL_SECTION_NAME" },
	{ OT_ERR_MODEL_UNKNOWN_KEY, "OT_ERR_MODEL_UNKNOWN_KEY" },
	{ OT_ERR_MODEL_MISSING_KEY, "OT_ERR_MODEL_MISSING_KEY" },
	{ OT_ERR_MODEL_VERSION, "OT_ERR_MODEL_VERSION" },
	{ OT_ERR_MODEL_NO_MODEL_SECTION, "OT_ERR_MODEL_NO_MODEL_SECTION" },
	{ OT_ERR_MODEL_FULL, "OT_ERR_MODEL_FULL" },
	{ OT_ERR_MODEL_UNKNOWN_POINT_KIND, "OT_ERR_MODEL_UNKNOWN_POINT_KIND" },
	{ OT_ERR_MODEL_RANGE, "OT_ERR_MODEL_RANGE" },
	{ OT_ERR_MODEL_KEY_NOT_ALLOWED, "OT_ERR_MODEL_KEY_NOT_ALLOWED" },
	{ OT_ERR_MODEL_UNKNOWN_PATTERN, "OT_ERR_MODEL_UNKNOWN_PATTERN" },
	{ OT_ERR_MODEL_FIRE_CAMO, "OT_ERR_MODEL_FIRE_CAMO" },
	{ OT_ERR_MODEL_NO_PARTS, "OT_ERR_MODEL_NO_PARTS" },
	{ OT_ERR_MODEL_UNKNOWN_SHAPE, "OT_ERR_MODEL_UNKNOWN_SHAPE" },
	{ OT_ERR_MODEL_UNKNOWN_MATERIAL, "OT_ERR_MODEL_UNKNOWN_MATERIAL" },
	{ OT_ERR_MODEL_TRANSFORM, "OT_ERR_MODEL_TRANSFORM" },
};

static int test_names_match_the_enumerators(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_names); i++) {
		OT_EXPECT(strcmp(ot_err_str(k_names[i].err), k_names[i].name) == 0);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_names_match_the_enumerators),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
