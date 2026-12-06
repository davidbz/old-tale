/* Fails on purpose. tests/CMakeLists.txt checks that the output names the
 * failed expression and the failing case. */
#include "ot_test.h"

static int test_fails_on_purpose(void)
{
	OT_EXPECT_EQ_I64(1, 2);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_fails_on_purpose),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
