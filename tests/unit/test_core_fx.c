#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "core/fx.h"
#include "ot_test.h"

enum {
	TABLE_STEPS = 1024,
	SIN_KNOT_SPACING = CORE_ANGLE_QUARTER_TURN / TABLE_STEPS,
	GRID_REACH = 64,
	SYMMETRY_REACH = 1024,
	RANDOM_VECTORS = 1000000,
	DIRECTION_STEP = CORE_ANGLE_FULL_TURN / CORE_FX_DIRECTIONS,
	DIRECTION_HALF_STEP = DIRECTION_STEP / 2,
	LAST_DIRECTION = CORE_FX_DIRECTIONS - 1,
	ROOT_SWEEP = 131072,
	WALK_TICKS = 1000,
	WALK_HEADING_STRIDE = 251,
	SWEEP_RADIUS = 1073741824,
};

static const double k_pi = 3.14159265358979323846;
static const double k_fx_one = CORE_FX_ONE;
static const double k_half_turn = CORE_ANGLE_HALF_TURN;
static const double k_table_steps = TABLE_STEPS;
static const double k_sweep_radius = SWEEP_RADIUS;
static const double k_correctly_rounded = 0.5 + 1e-9;
static const double k_trig_tolerance = 2.0;
/* Half a step from rounding, plus at most 0.0009 of a step from interpolating the table. */
static const double k_angle_tolerance = 0.501;

static const core_fx k_sin_table[] = {
#include "core/fx_sin_table.inc"
};

static const core_fx k_atan_table[] = {
#include "core/fx_atan_table.inc"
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

typedef struct mul_div_case {
	core_fx a;
	core_fx b;
	core_fx c;
	core_fx want;
} mul_div_case;

static const mul_div_case k_mul_div_cases[] = {
	{ 36062, 4915, 36062, 4915 },
	{ 7, 1, 3, 2 },
	{ 7, 1, -3, -2 },
	{ -7, -1, -3, -2 },
	{ 1, 1, 2, 0 },
	{ 3, 1, 2, 2 },
	{ -3, 1, 2, -2 },
	{ 5, -1, 2, -2 },
	{ INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX },
	{ INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN },
	{ INT32_MIN, INT32_MAX, INT32_MAX, INT32_MIN },
};

static const core_fx k_walk_speeds[] = { 6554, CORE_FX_ONE / 2, CORE_FX_ONE / 8 };

typedef struct symmetry {
	int32_t x_sign;
	int32_t y_sign;
	int32_t turn;
	core_angle offset;
	bool swap;
} symmetry;

static const symmetry k_symmetries[] = {
	{ 1, 1, 1, 0, false },
	{ -1, 1, -1, 0, false },
	{ 1, -1, -1, CORE_ANGLE_HALF_TURN, false },
	{ -1, -1, 1, CORE_ANGLE_HALF_TURN, false },
	{ 1, 1, -1, CORE_ANGLE_HALF_TURN + CORE_ANGLE_QUARTER_TURN, true },
	{ -1, 1, 1, CORE_ANGLE_QUARTER_TURN, true },
	{ 1, -1, 1, CORE_ANGLE_HALF_TURN + CORE_ANGLE_QUARTER_TURN, true },
	{ -1, -1, -1, CORE_ANGLE_QUARTER_TURN, true },
};

static const uint64_t k_random_seed = 20261208;
static const uint64_t k_lcg_multiplier = 6364136223846793005ULL;
static const uint64_t k_lcg_increment = 1442695040888963407ULL;
static const uint32_t k_magnitude_shift = 33U;
static const uint32_t k_shape_shift = 58U;

static const core_fx k_extremes[] = { INT32_MIN, -1000000007, -65536, -1, 0, 1, 3, 65536, 123456789, INT32_MAX };

static const fx_case k_length_cases[] = {
	{ CORE_FX_ONE, 0, CORE_FX_ONE },
	{ 0, -5 * CORE_FX_ONE, 5 * CORE_FX_ONE },
	{ 3 * CORE_FX_ONE, 4 * CORE_FX_ONE, 5 * CORE_FX_ONE },
	{ -3 * CORE_FX_ONE, -4 * CORE_FX_ONE, 5 * CORE_FX_ONE },
	{ 1, 1, 1 },
	{ 2, -3, 4 },
	{ INT32_MAX, 0, INT32_MAX },
	{ 0, INT32_MIN + 1, INT32_MAX },
	{ 1518500249, -1518500249, INT32_MAX },
};

typedef struct delta_case {
	core_angle from;
	core_angle to;
	int32_t want;
} delta_case;

static const delta_case k_delta_cases[] = {
	{ 100, 300, 200 },
	{ 300, 100, -200 },
	{ UINT16_MAX, 1, 2 },
	{ 1, UINT16_MAX, -2 },
	{ 0, CORE_ANGLE_HALF_TURN - 1, CORE_ANGLE_HALF_TURN - 1 },
	{ 0, CORE_ANGLE_HALF_TURN + 1, 1 - CORE_ANGLE_HALF_TURN },
	{ 0, CORE_ANGLE_HALF_TURN, -CORE_ANGLE_HALF_TURN },
	{ CORE_ANGLE_HALF_TURN, 0, -CORE_ANGLE_HALF_TURN },
};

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

static int test_atan_table_is_correctly_rounded(void)
{
	const double steps_per_radian = (double)CORE_ANGLE_HALF_TURN * (double)CORE_FX_ONE / k_pi;
	OT_EXPECT_EQ_I64((int64_t)OT_TEST_COUNT(k_atan_table), TABLE_STEPS + 1);
	for (int32_t i = 0; i <= TABLE_STEPS; i++) {
		const double exact = atan((double)i / k_table_steps) * steps_per_radian;
		OT_EXPECT(table_error(k_atan_table[i], exact) <= k_correctly_rounded);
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

static int expect_angle_of(core_fx dx, core_fx dy)
{
	if (dx == 0 && dy == 0) {
		return 0;
	}
	const double want = atan2(dx, -(double)dy) * k_half_turn / k_pi;
	const double off = remainder(core_fx_angle_of(dx, dy) - want, CORE_ANGLE_FULL_TURN);
	if (fabs(off) > k_angle_tolerance) {
		(void)fprintf(stderr, "angle_of(%" PRId32 ", %" PRId32 ") is %f steps from atan2\n", dx, dy, off);
		return 1;
	}
	return 0;
}

static int expect_symmetric(core_fx dx, core_fx dy)
{
	if (dx == 0 && dy == 0) {
		return 0;
	}
	const core_angle a = core_fx_angle_of(dx, dy);
	for (size_t i = 0; i < OT_TEST_COUNT(k_symmetries); i++) {
		const symmetry *s = &k_symmetries[i];
		const core_fx x = s->x_sign * (s->swap ? dy : dx);
		const core_fx y = s->y_sign * (s->swap ? dx : dy);
		if (core_fx_angle_of(x, y) != (core_angle)(s->offset + (s->turn * a))) {
			(void)fprintf(stderr, "angle_of(%" PRId32 ", %" PRId32 ") breaks symmetry %zu\n", dx, dy, i);
			return 1;
		}
	}
	return 0;
}

static uint64_t next_random(uint64_t *state)
{
	*state = (*state * k_lcg_multiplier) + k_lcg_increment;
	return *state;
}

static core_fx random_component(uint64_t *state)
{
	const uint64_t magnitude = next_random(state) >> k_magnitude_shift;
	const uint64_t shape = next_random(state) >> k_shape_shift;
	const core_fx value = (core_fx)(magnitude >> (shape >> 1U));
	return (shape & 1U) != 0 ? -value : value;
}

static int test_angle_of_is_symmetric_on_a_grid(void)
{
	for (core_fx dx = -SYMMETRY_REACH; dx <= SYMMETRY_REACH; dx++) {
		for (core_fx dy = -SYMMETRY_REACH; dy <= SYMMETRY_REACH; dy++) {
			OT_EXPECT(expect_symmetric(dx, dy) == 0);
		}
	}
	return 0;
}

static int test_angle_of_is_symmetric_on_random_vectors(void)
{
	uint64_t state = k_random_seed;
	for (int32_t i = 0; i < RANDOM_VECTORS; i++) {
		const core_fx dx = random_component(&state);
		OT_EXPECT(expect_symmetric(dx, random_component(&state)) == 0);
	}
	return 0;
}

static int test_angle_of_follows_atan2_on_a_grid(void)
{
	for (core_fx dx = -GRID_REACH; dx <= GRID_REACH; dx++) {
		for (core_fx dy = -GRID_REACH; dy <= GRID_REACH; dy++) {
			OT_EXPECT(expect_angle_of(dx, dy) == 0);
		}
	}
	return 0;
}

static int test_angle_of_follows_atan2_at_the_extremes(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_extremes); i++) {
		for (size_t j = 0; j < OT_TEST_COUNT(k_extremes); j++) {
			OT_EXPECT(expect_angle_of(k_extremes[i], k_extremes[j]) == 0);
		}
	}
	return 0;
}

static int test_angle_of_follows_atan2_all_the_way_round(void)
{
	for (int32_t a = 0; a < CORE_ANGLE_FULL_TURN; a++) {
		const core_fx dx = (core_fx)lround(sin(radians(a)) * k_sweep_radius);
		const core_fx dy = (core_fx)lround(-cos(radians(a)) * k_sweep_radius);
		OT_EXPECT(expect_angle_of(dx, dy) == 0);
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

static int test_mul_div_rounds_the_whole_product_once(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_mul_div_cases); i++) {
		const mul_div_case *c = &k_mul_div_cases[i];
		OT_EXPECT_EQ_I64(core_fx_mul_div(c->a, c->b, c->c), c->want);
	}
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

static int test_length_rounds_to_nearest(void)
{
	OT_EXPECT(expect_cases(core_fx_length, k_length_cases, OT_TEST_COUNT(k_length_cases)) == 0);
	return 0;
}

static int test_angle_delta_takes_the_shortest_turn(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_delta_cases); i++) {
		OT_EXPECT_EQ_I64(core_angle_delta(k_delta_cases[i].from, k_delta_cases[i].to), k_delta_cases[i].want);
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
	OT_TEST_CASE(test_atan_table_is_correctly_rounded),
	OT_TEST_CASE(test_sin_and_cos_follow_libm),
	OT_TEST_CASE(test_sin_and_cos_are_exact_on_the_axes),
	OT_TEST_CASE(test_angle_of_follows_atan2_on_a_grid),
	OT_TEST_CASE(test_angle_of_follows_atan2_at_the_extremes),
	OT_TEST_CASE(test_angle_of_follows_atan2_all_the_way_round),
	OT_TEST_CASE(test_angle_of_is_symmetric_on_a_grid),
	OT_TEST_CASE(test_angle_of_is_symmetric_on_random_vectors),
	OT_TEST_CASE(test_mul_and_div_round_to_nearest),
	OT_TEST_CASE(test_mul_and_div_round_halves_to_even),
	OT_TEST_CASE(test_mul_div_rounds_the_whole_product_once),
	OT_TEST_CASE(test_walking_out_and_back_returns_home),
	OT_TEST_CASE(test_isqrt64_is_the_exact_floor),
	OT_TEST_CASE(test_length_rounds_to_nearest),
	OT_TEST_CASE(test_angle_delta_takes_the_shortest_turn),
	OT_TEST_CASE(test_direction32_wraps_around_north),
	OT_TEST_CASE(test_direction32_steps_at_each_boundary),
	OT_TEST_CASE(test_direction32_is_the_nearest_of_32),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
