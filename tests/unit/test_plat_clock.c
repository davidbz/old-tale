#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "ot_test.h"
#include "platform/clock.h"

enum {
	MS_NS = 1000000,
	MS_PER_SECOND = 1000,
	FRAMES_PER_SECOND = 60,
	SHORT_FRAME_NS = 16666666,
	LONG_FRAME_NS = 16666667,
	LONG_FRAMES = 40,
};

static const uint64_t k_three_seconds_ns = UINT64_C(3000000000);
static const int64_t k_three_seconds_units = 3600;
static const uint64_t k_longest_ns_in_units = UINT64_C(22136092888451);

static int test_milliseconds_add_up_to_a_second(void)
{
	uint32_t carry = 0;
	uint64_t units = 0;
	for (int32_t i = 0; i < MS_PER_SECOND; i++) {
		units += plat_units_from_ns(MS_NS, &carry);
	}
	OT_EXPECT_EQ_I64((int64_t)units, PLAT_UNITS_PER_SECOND);
	OT_EXPECT_EQ_I64(carry, 0);
	return 0;
}

static int test_sixty_measured_frames_of_one_second_give_1200_units(void)
{
	uint32_t carry = 0;
	uint64_t units = 0;
	for (int32_t i = 0; i < FRAMES_PER_SECOND; i++) {
		units += plat_units_from_ns(i < LONG_FRAMES ? LONG_FRAME_NS : SHORT_FRAME_NS, &carry);
	}
	OT_EXPECT_EQ_I64((int64_t)units, PLAT_UNITS_PER_SECOND);
	OT_EXPECT_EQ_I64(carry, 0);
	return 0;
}

static int test_whole_seconds_leave_no_carry(void)
{
	uint32_t carry = 0;
	OT_EXPECT_EQ_I64((int64_t)plat_units_from_ns(k_three_seconds_ns, &carry), k_three_seconds_units);
	OT_EXPECT_EQ_I64(carry, 0);
	return 0;
}

static int test_the_longest_time_does_not_overflow(void)
{
	uint32_t carry = 0;
	OT_EXPECT(plat_units_from_ns(UINT64_MAX, &carry) == k_longest_ns_in_units);
	return 0;
}

static int test_script_frames_step_once_every_three(void)
{
	static const plat_frame_time k_frames[] = { { 0, 20 }, { 0, 40 }, { 1, 0 }, { 0, 20 }, { 0, 40 }, { 1, 0 } };
	uint32_t alpha = 0;
	for (size_t i = 0; i < sizeof(k_frames) / sizeof(k_frames[0]); i++) {
		const plat_frame_time time = plat_frame_time_advance(alpha, PLAT_UNITS_PER_FRAME);
		OT_EXPECT_EQ_I64(time.steps, k_frames[i].steps);
		OT_EXPECT_EQ_I64(time.alpha, k_frames[i].alpha);
		alpha = time.alpha;
	}
	return 0;
}

typedef struct advance_case {
	uint32_t alpha;
	uint64_t units;
	plat_frame_time expected;
} advance_case;

static const advance_case k_advance_cases[] = {
	{ 59, 1, { 1, 0 } },
	{ 10, 125, { 2, 15 } },
	{ 0, 300, { 5, 0 } },
	{ 30, 600, { 5, 30 } },
	{ 0, UINT64_C(1000000000000), { 5, 40 } },
	{ 40, 20, { 1, 0 } },
};

static int test_advance_steps_and_carries_the_leftover(void)
{
	for (size_t i = 0; i < sizeof(k_advance_cases) / sizeof(k_advance_cases[0]); i++) {
		const advance_case *c = &k_advance_cases[i];
		const plat_frame_time time = plat_frame_time_advance(c->alpha, c->units);
		if (time.steps != c->expected.steps || time.alpha != c->expected.alpha) {
			(void)fprintf(stderr, "case %zu: %u steps and alpha %u\n", i, (unsigned)time.steps, (unsigned)time.alpha);
			return 1;
		}
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_milliseconds_add_up_to_a_second),
	OT_TEST_CASE(test_sixty_measured_frames_of_one_second_give_1200_units),
	OT_TEST_CASE(test_whole_seconds_leave_no_carry),
	OT_TEST_CASE(test_the_longest_time_does_not_overflow),
	OT_TEST_CASE(test_script_frames_step_once_every_three),
	OT_TEST_CASE(test_advance_steps_and_carries_the_leftover),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
