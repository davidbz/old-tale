#include <stddef.h>
#include <string.h>

#include "ot_err.h"
#include "ot_test.h"

static int test_ok_is_zero(void)
{
	OT_EXPECT_EQ_I64(OT_OK, 0);
	return 0;
}

/* The _Static_assert in ot_err.c catches a missing last name. This test
 * catches a gap in the middle, which a designated initializer leaves NULL. */
static int test_every_value_has_a_name(void)
{
	for (int i = 0; i < OT_ERR_COUNT; i++) {
		const char *name = ot_err_str((ot_err)i);
		OT_EXPECT(name != NULL);
		OT_EXPECT(strncmp(name, "OT_", 3) == 0);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_ok_is_zero),
	OT_TEST_CASE(test_every_value_has_a_name),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
