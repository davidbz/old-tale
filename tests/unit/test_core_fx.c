#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "core/fx.h"
#include "ot_test.h"

enum {
	TABLE_STEPS = 1024,
	SIN_KNOT_SPACING = CORE_ANGLE_QUARTER_TURN / TABLE_STEPS,
	DIRECTION_STEP = CORE_ANGLE_FULL_TURN / CORE_FX_DIRECTIONS,
	DIRECTION_HALF_STEP = DIRECTION_STEP / 2,
	LAST_DIRECTION = CORE_FX_DIRECTIONS - 1,
	ROOT_SWEEP = 131072,
	WALK_TICKS = 1000,
	WALK_HEADING_STRIDE = 251,
};

static const double k_pi = 3.14159265358979323846;
static const double k_fx_one = CORE_FX_ONE;
static const double k_half_turn = CORE_ANGLE_HALF_TURN;
static const double k_correctly_rounded = 0.5 + 1e-9;
static const double k_trig_tolerance = 2.0;

static const core_fx k_sin_table[] = {
#include "core/fx_sin_table.inc"
};

typedef struct fx_case {
	core_fx a;
	core_fx b;
	core_fx want;
} fx_case;

static const fx_case k_mul_cases[] = {
	{ -3, 1, 0 },
	{ 3, -1, 0 },
	{ 32767, 1, 0 },
	{ 32769, 1, 1 },
	{ -32769, 1, -1 },
	{ 2 * CORE_FX_ONE, 3 * CORE_FX_ONE, 6 * CORE_FX_ONE },
	{ -2 * CORE_FX_ONE, 3 * CORE_FX_ONE, -6 * CORE_FX_ONE },
	{ 3 * CORE_FX_ONE / 2, -3 * CORE_FX_ONE / 2, -9 * CORE_FX_ONE / 4 },
	{ INT32_MAX, CORE_FX_ONE, INT32_MAX },
	{ INT32_MIN, CORE_FX_ONE, INT32_MIN },
	{ INT32_MAX, -CORE_FX_ONE, -INT32_MAX },
	{ INT32_MIN + 1, -CORE_FX_ONE, INT32_MAX },
	{ INT32_MIN, CORE_FX_ONE / 2, INT32_MIN / 2 },
	{ INT32_MAX, 1, 32768 },
	{ INT32_MAX, -1, -32768 },
	{ INT32_MIN, 1, -32768 },
	{ INT32_MIN + 1, 1, -32768 },
};

static const fx_case k_div_cases[] = {
	{ CORE_FX_ONE, 3 * CORE_FX_ONE, 21845 },
	{ -CORE_FX_ONE, 3 * CORE_FX_ONE, -21845 },
	{ 2 * CORE_FX_ONE, -3 * CORE_FX_ONE, -43691 },
	{ -2 * CORE_FX_ONE, -3 * CORE_FX_ONE, 43691 },
	{ 2, -3, -43691 },
	{ -1, -3, 21845 },
	{ 6 * CORE_FX_ONE, 3 * CORE_FX_ONE, 2 * CORE_FX_ONE },
	{ -6 * CORE_FX_ONE, 3 * CORE_FX_ONE, -2 * CORE_FX_ONE },
	{ 1, INT32_MAX, 0 },
	{ -1, INT32_MAX, 0 },
	{ INT32_MAX, CORE_FX_ONE, INT32_MAX },
	{ INT32_MIN, CORE_FX_ONE, INT32_MIN },
	{ INT32_MAX, -CORE_FX_ONE, -INT32_MAX },
	{ INT32_MIN, 2 * CORE_FX_ONE, INT32_MIN / 2 },
	{ INT32_MIN, INT32_MIN, CORE_FX_ONE },
	{ INT32_MAX, INT32_MAX, CORE_FX_ONE },
	{ INT32_MIN, INT32_MAX, -65536 },
	{ INT32_MAX, INT32_MIN, -65536 },
};

static const fx_case k_mul_halves[] = {
	{ 32768, -1, 0 },
	{ 3 * 32768, 1, 2 },
	{ -3 * 32768, 1, -2 },
	{ -5 * 32768, -1, 2 },
};

static const fx_case k_div_halves[] = {
	{ -1, 2 * CORE_FX_ONE, 0 },
	{ 3, -2 * CORE_FX_ONE, -2 },
	{ -3, -2 * CORE_FX_ONE, 2 },
	{ 5, 2 * CORE_FX_ONE, 2 },
};

static const core_fx k_walk_speeds[] = { 6554, CORE_FX_ONE / 2, CORE_FX_ONE / 8 };

static const uint64_t k_large_roots[] = { 2147483648, 3037000499, 3037000500, UINT32_MAX };

typedef struct axis_case {
	core_angle a;
	core_fx sin;
	core_fx cos;
} axis_case;

static const axis_case k_axes[] = {
	{ 0, 0, CORE_FX_ONE },
	{ CORE_ANGLE_QUARTER_TURN, CORE_FX_ONE, 0 },
	{ CORE_ANGLE_HALF_TURN, 0, -CORE_FX_ONE },
	{ CORE_ANGLE_HALF_TURN + CORE_ANGLE_QUARTER_TURN, -CORE_FX_ONE, 0 },
};

static double radians(int32_t steps)
{
	return steps * k_pi / k_half_turn;
}

static double table_error(core_fx entry, double exact)
{
	return fabs((double)entry - exact);
}

static int test_sin_table_is_correctly_rounded(void)
{
	OT_EXPECT_EQ_I64((int64_t)OT_TEST_COUNT(k_sin_table), TABLE_STEPS + 1);
	for (int32_t i = 0; i <= TABLE_STEPS; i++) {
		const double exact = sin(radians(i * SIN_KNOT_SPACING)) * k_fx_one;
		OT_EXPECT(table_error(k_sin_table[i], exact) <= k_correctly_rounded);
	}
	return 0;
}

static int test_sin_and_cos_follow_libm(void)
{
	for (int32_t a = 0; a < CORE_ANGLE_FULL_TURN; a++) {
		OT_EXPECT(table_error(core_fx_sin((core_angle)a), sin(radians(a)) * k_fx_one) <= k_trig_tolerance);
		OT_EXPECT(table_error(core_fx_cos((core_angle)a), cos(radians(a)) * k_fx_one) <= k_trig_tolerance);
	}
	return 0;
}

static int test_sin_and_cos_are_exact_on_the_axes(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_axes); i++) {
		OT_EXPECT_EQ_I64(core_fx_sin(k_axes[i].a), k_axes[i].sin);
		OT_EXPECT_EQ_I64(core_fx_cos(k_axes[i].a), k_axes[i].cos);
	}
	return 0;
}

static int expect_cases(core_fx (*op)(core_fx, core_fx), const fx_case *cases, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		OT_EXPECT_EQ_I64(op(cases[i].a, cases[i].b), cases[i].want);
	}
	return 0;
}

static int test_mul_and_div_round_to_nearest(void)
{
	OT_EXPECT(expect_cases(core_fx_mul, k_mul_cases, OT_TEST_COUNT(k_mul_cases)) == 0);
	OT_EXPECT(expect_cases(core_fx_div, k_div_cases, OT_TEST_COUNT(k_div_cases)) == 0);
	return 0;
}

static int test_mul_and_div_round_halves_to_even(void)
{
	OT_EXPECT(expect_cases(core_fx_mul, k_mul_halves, OT_TEST_COUNT(k_mul_halves)) == 0);
	OT_EXPECT(expect_cases(core_fx_div, k_div_halves, OT_TEST_COUNT(k_div_halves)) == 0);
	return 0;
}

static void walk(core_fx speed, core_angle heading, int64_t *x, int64_t *y)
{
	for (int32_t tick = 0; tick < WALK_TICKS; tick++) {
		*x += core_fx_mul(speed, core_fx_sin(heading));
		*y -= core_fx_mul(speed, core_fx_cos(heading));
	}
}

static int expect_walk_returns_home(core_fx speed)
{
	for (int32_t h = 0; h < CORE_ANGLE_FULL_TURN; h += WALK_HEADING_STRIDE) {
		int64_t x = 0;
		int64_t y = 0;
		walk(speed, (core_angle)h, &x, &y);
		walk(speed, (core_angle)(h + CORE_ANGLE_HALF_TURN), &x, &y);
		OT_EXPECT_EQ_I64(x, 0);
		OT_EXPECT_EQ_I64(y, 0);
	}
	return 0;
}

static int test_walking_out_and_back_returns_home(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_walk_speeds); i++) {
		OT_EXPECT(expect_walk_returns_home(k_walk_speeds[i]) == 0);
	}
	return 0;
}

static int expect_root_around_square(uint64_t k)
{
	OT_EXPECT_EQ_I64(core_isqrt64((k * k) - 1), (int64_t)k - 1);
	OT_EXPECT_EQ_I64(core_isqrt64(k * k), (int64_t)k);
	OT_EXPECT_EQ_I64(core_isqrt64((k * k) + 1), (int64_t)k);
	return 0;
}

static int test_isqrt64_is_the_exact_floor(void)
{
	for (uint64_t k = 1; k < ROOT_SWEEP; k++) {
		OT_EXPECT(expect_root_around_square(k) == 0);
	}
	for (size_t i = 0; i < OT_TEST_COUNT(k_large_roots); i++) {
		OT_EXPECT(expect_root_around_square(k_large_roots[i]) == 0);
	}
	OT_EXPECT_EQ_I64(core_isqrt64(UINT64_MAX), UINT32_MAX);
	return 0;
}

static int test_direction32_wraps_around_north(void)
{
	OT_EXPECT_EQ_I64(core_fx_direction32(0), 0);
	OT_EXPECT_EQ_I64(core_fx_direction32(UINT16_MAX), 0);
	OT_EXPECT_EQ_I64(core_fx_direction32(CORE_ANGLE_FULL_TURN - DIRECTION_HALF_STEP - 1), LAST_DIRECTION);
	OT_EXPECT_EQ_I64(core_fx_direction32(CORE_ANGLE_FULL_TURN - DIRECTION_HALF_STEP), 0);
	return 0;
}

static int test_direction32_steps_at_each_boundary(void)
{
	for (int32_t d = 1; d < CORE_FX_DIRECTIONS; d++) {
		const int32_t first = (d * DIRECTION_STEP) - DIRECTION_HALF_STEP;
		OT_EXPECT_EQ_I64(core_fx_direction32((core_angle)(first - 1)), d - 1);
		OT_EXPECT_EQ_I64(core_fx_direction32((core_angle)first), d);
	}
	return 0;
}

static int test_direction32_is_the_nearest_of_32(void)
{
	for (int32_t a = 0; a < CORE_ANGLE_FULL_TURN; a++) {
		const int32_t d = core_fx_direction32((core_angle)a);
		const int32_t past_start =
			(a + CORE_ANGLE_FULL_TURN + DIRECTION_HALF_STEP - (d * DIRECTION_STEP)) % CORE_ANGLE_FULL_TURN;
		OT_EXPECT(d >= 0 && d < CORE_FX_DIRECTIONS && past_start < DIRECTION_STEP);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_sin_table_is_correctly_rounded),
	OT_TEST_CASE(test_sin_and_cos_follow_libm),
	OT_TEST_CASE(test_sin_and_cos_are_exact_on_the_axes),
	OT_TEST_CASE(test_mul_and_div_round_to_nearest),
	OT_TEST_CASE(test_mul_and_div_round_halves_to_even),
	OT_TEST_CASE(test_walking_out_and_back_returns_home),
	OT_TEST_CASE(test_isqrt64_is_the_exact_floor),
	OT_TEST_CASE(test_direction32_wraps_around_north),
	OT_TEST_CASE(test_direction32_steps_at_each_boundary),
	OT_TEST_CASE(test_direction32_is_the_nearest_of_32),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
