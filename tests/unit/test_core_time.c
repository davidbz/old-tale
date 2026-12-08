#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/time.h"
#include "ot_test.h"

static const int64_t k_ns_per_second = 1000000000;
static const int64_t k_ns_per_ms = 1000000;
static const int64_t k_ms_789 = 789;
static const int64_t k_ms_999 = 999;
static const int64_t k_2024_02_29_s = 1709164800;
static const int64_t k_2024_01_01_s = 1704067200;
static const int64_t k_1900_01_01_s = -2208988800;
static const int64_t k_2026_12_08_10h_s = 1796724000;
static const int64_t k_2026_01_01_s = 1767225600;
static const int64_t k_2000_02_29_s = 951782400;
static const int64_t k_2000_03_01_s = 951868800;
static const int64_t k_1900_03_01_s = -2203891200;
static const int64_t k_2100_03_01_s = 4107542400;

typedef struct format_case {
	core_utc t;
	const char *want;
} format_case;

static int test_format_writes_iso_8601_utc(void)
{
	const format_case cases[] = {
		{ 0, "1970-01-01T00:00:00.000Z" },
		{ (k_2024_02_29_s * k_ns_per_second) + (k_ms_789 * k_ns_per_ms), "2024-02-29T00:00:00.789Z" },
		{ (k_2024_01_01_s * k_ns_per_second) - 1, "2023-12-31T23:59:59.999Z" },
		{ -1, "1969-12-31T23:59:59.999Z" },
		{ -k_ms_999 * k_ns_per_ms, "1969-12-31T23:59:59.001Z" },
		{ k_1900_01_01_s * k_ns_per_second, "1900-01-01T00:00:00.000Z" },
		{ (k_1900_03_01_s * k_ns_per_second) - 1, "1900-02-28T23:59:59.999Z" },
		{ k_1900_03_01_s * k_ns_per_second, "1900-03-01T00:00:00.000Z" },
		{ k_2000_02_29_s * k_ns_per_second, "2000-02-29T00:00:00.000Z" },
		{ k_2000_03_01_s * k_ns_per_second, "2000-03-01T00:00:00.000Z" },
		{ (k_2100_03_01_s * k_ns_per_second) - 1, "2100-02-28T23:59:59.999Z" },
		{ k_2100_03_01_s * k_ns_per_second, "2100-03-01T00:00:00.000Z" },
		{ k_2026_12_08_10h_s * k_ns_per_second, "2026-12-08T10:00:00.000Z" },
		{ INT64_MIN, "1677-09-21T00:12:43.145Z" },
		{ INT64_MAX, "2262-04-11T23:47:16.854Z" },
	};
	for (size_t i = 0; i < OT_TEST_COUNT(cases); i++) {
		char text[CORE_TIME_TEXT_SIZE];
		core_time_format(cases[i].t, text, sizeof text);
		if (strcmp(text, cases[i].want) != 0) {
			(void)fprintf(stderr, "got %s, want %s\n", text, cases[i].want);
			return 1;
		}
	}
	return 0;
}

static int test_now_is_after_2026_01_01(void)
{
	core_utc now = 0;
	OT_EXPECT_EQ_I64(core_time_now(&now), OT_OK);
	OT_EXPECT(now > k_2026_01_01_s * k_ns_per_second);
	return 0;
}

typedef struct unix_case {
	int64_t seconds;
	int64_t nanoseconds;
	ot_err want;
	core_utc t;
} unix_case;

static int test_from_unix_rejects_times_outside_int64_nanoseconds(void)
{
	const int64_t last_whole_second = INT64_MAX / k_ns_per_second;
	const int64_t ns_left_at_the_last_second = INT64_MAX % k_ns_per_second;
	const unix_case cases[] = {
		{ last_whole_second, ns_left_at_the_last_second, OT_OK, INT64_MAX },
		{ -last_whole_second, 0, OT_OK, -last_whole_second * k_ns_per_second },
		{ last_whole_second, ns_left_at_the_last_second + 1, OT_ERR_CLOCK, 0 },
		{ last_whole_second + 1, 0, OT_ERR_CLOCK, 0 },
		{ -last_whole_second - 1, 0, OT_ERR_CLOCK, 0 },
		{ INT64_MAX, 0, OT_ERR_CLOCK, 0 },
		{ INT64_MIN, 0, OT_ERR_CLOCK, 0 },
		{ 0, -1, OT_ERR_CLOCK, 0 },
		{ 0, k_ns_per_second, OT_ERR_CLOCK, 0 },
	};
	for (size_t i = 0; i < OT_TEST_COUNT(cases); i++) {
		core_utc t = 0;
		OT_EXPECT_EQ_I64(core_time_from_unix(cases[i].seconds, cases[i].nanoseconds, &t), cases[i].want);
		OT_EXPECT_EQ_I64(t, cases[i].t);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_format_writes_iso_8601_utc),
	OT_TEST_CASE(test_now_is_after_2026_01_01),
	OT_TEST_CASE(test_from_unix_rejects_times_outside_int64_nanoseconds),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
