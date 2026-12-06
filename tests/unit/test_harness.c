#include <stdbool.h>
#include <stdint.h>

#include "ot_test.h"

static int test_expect_passes_on_true(void)
{
	const bool passes = true;
	OT_EXPECT(passes);
	return 0;
}

static int test_expect_eq_compares_as_int64(void)
{
	const uint8_t small = 200;
	OT_EXPECT_EQ_I64(small, 200);
	OT_EXPECT_EQ_I64(INT64_MIN, INT64_MIN);
	return 0;
}

static int fails_on_false(void)
{
	OT_EXPECT(0 == 1);
	return 0;
}

static int test_expect_returns_one_on_false(void)
{
	OT_EXPECT_EQ_I64(fails_on_false(), 1);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_expect_passes_on_true),
	OT_TEST_CASE(test_expect_eq_compares_as_int64),
	OT_TEST_CASE(test_expect_returns_one_on_false),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
