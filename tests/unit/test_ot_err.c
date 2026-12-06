#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"

/* OT_OK == 0 is a _Static_assert in ot_err.h, and -Wswitch-enum makes every
 * value need a case in ot_err_str(). This test checks the names themselves. */
static int test_names_match_the_enumerators(void)
{
	OT_EXPECT(strcmp(ot_err_str(OT_OK), "OT_OK") == 0);
	OT_EXPECT(strcmp(ot_err_str(OT_ERR_ARGS), "OT_ERR_ARGS") == 0);
	OT_EXPECT(strcmp(ot_err_str(OT_ERR_PLATFORM), "OT_ERR_PLATFORM") == 0);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_names_match_the_enumerators),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
