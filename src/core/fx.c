#include "core/fx.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

enum {
	TABLE_STEPS = 1024,
	SIN_FRACTION_BITS = 4,
	DIRECTION_STEP = CORE_ANGLE_FULL_TURN / CORE_FX_DIRECTIONS,
	DIRECTION_HALF_STEP = DIRECTION_STEP / 2,
};

_Static_assert(((uint32_t)TABLE_STEPS << (uint32_t)SIN_FRACTION_BITS) == CORE_ANGLE_QUARTER_TURN,
	"SIN_FRACTION_BITS is log2 of the angle per table step");
_Static_assert((DIRECTION_STEP * CORE_FX_DIRECTIONS) == CORE_ANGLE_FULL_TURN, "the directions split a turn evenly");

static const uint32_t k_atan_fraction_bits = 20U;
static const uint64_t k_root_top_bit = 1ULL << 62U;
static const uint32_t k_square_bits_per_root_bit = 2U;

static const core_fx k_sin_table[TABLE_STEPS + 1] = {
#include "core/fx_sin_table.inc"
};

/* atan(i / TABLE_STEPS) in core_fx steps of core_angle. */
static const core_fx k_atan_table[TABLE_STEPS + 1] = {
#include "core/fx_atan_table.inc"
};

static int64_t floor_div(int64_t n, int64_t d)
{
	const int64_t quotient = n / d;
	const bool inexact = n % d != 0;
	const bool negative = (n < 0) != (d < 0);
	return inexact && negative ? quotient - 1 : quotient;
}

static int64_t round_div(int64_t n, int64_t d)
{
	const int64_t half = d / 2;
	const int64_t up = floor_div(n + half, d);
	const bool even_divisor = d % 2 == 0;
	const bool on_half = (n + half) % d == 0;
	const bool odd = up % 2 != 0;
	return even_divisor && on_half && odd ? up - 1 : up;
}

static core_fx narrow(int64_t value)
{
	assert(value >= INT32_MIN && value <= INT32_MAX);
	return (core_fx)value;
}

core_fx core_fx_mul_div(core_fx a, core_fx b, core_fx c)
{
	assert(c != 0);
	return narrow(round_div((int64_t)a * b, c));
}

core_fx core_fx_mul(core_fx a, core_fx b)
{
	return core_fx_mul_div(a, b, CORE_FX_ONE);
}

core_fx core_fx_div(core_fx a, core_fx b)
{
	return core_fx_mul_div(a, CORE_FX_ONE, b);
}

/* The table must not decrease. */
static core_fx interpolate(const core_fx *table, uint32_t position, uint32_t fraction_bits)
{
	assert(position >> fraction_bits <= TABLE_STEPS);
	uint32_t index = position >> fraction_bits;
	if (index == TABLE_STEPS) {
		index = TABLE_STEPS - 1;
	}
	const uint64_t fraction = position - (index << fraction_bits);
	const uint64_t rise = (uint64_t)(table[index + 1] - table[index]);
	const uint64_t half = 1ULL << (fraction_bits - 1U);
	return table[index] + (core_fx)(((rise * fraction) + half) >> fraction_bits);
}

core_fx core_fx_sin(core_angle a)
{
	const int32_t within = a % CORE_ANGLE_QUARTER_TURN;
	const bool falling = a % CORE_ANGLE_HALF_TURN >= CORE_ANGLE_QUARTER_TURN;
	const int32_t from_axis = falling ? CORE_ANGLE_QUARTER_TURN - within : within;
	const core_fx height = interpolate(k_sin_table, (uint32_t)from_axis, SIN_FRACTION_BITS);
	return a >= CORE_ANGLE_HALF_TURN ? -height : height;
}

core_fx core_fx_cos(core_angle a)
{
	return core_fx_sin((core_angle)(a + CORE_ANGLE_QUARTER_TURN));
}

static uint64_t unsigned_abs(int32_t value)
{
	return value < 0 ? 0U - (uint64_t)value : (uint64_t)value;
}

static int32_t octant_steps(uint64_t small, uint64_t large)
{
	assert(small <= large && large != 0);
	const uint64_t ratio = ((small * TABLE_STEPS) << k_atan_fraction_bits) / large;
	return narrow(round_div(interpolate(k_atan_table, (uint32_t)ratio, k_atan_fraction_bits), CORE_FX_ONE));
}

core_angle core_fx_angle_of(core_fx dx, core_fx dy)
{
	assert(dx != 0 || dy != 0);
	const uint64_t across = unsigned_abs(dx);
	const uint64_t along = unsigned_abs(dy);
	int32_t from_north =
		across <= along ? octant_steps(across, along) : CORE_ANGLE_QUARTER_TURN - octant_steps(along, across);
	if (dy > 0) {
		from_north = CORE_ANGLE_HALF_TURN - from_north;
	}
	if (dx < 0) {
		from_north = CORE_ANGLE_FULL_TURN - from_north;
	}
	return (core_angle)from_north;
}

int32_t core_angle_delta(core_angle from, core_angle to)
{
	const int32_t turn = (core_angle)(to - from);
	return turn >= CORE_ANGLE_HALF_TURN ? turn - CORE_ANGLE_FULL_TURN : turn;
}

uint32_t core_isqrt64(uint64_t n)
{
	uint64_t root = 0;
	uint64_t rest = n;
	for (uint64_t bit = k_root_top_bit; bit != 0; bit >>= k_square_bits_per_root_bit) {
		const uint64_t trial = root + bit;
		root >>= 1U;
		if (rest >= trial) {
			rest -= trial;
			root += bit;
		}
	}
	return (uint32_t)root;
}

int32_t core_fx_direction32(core_angle a)
{
	return (int32_t)((((uint32_t)a + DIRECTION_HALF_STEP) / DIRECTION_STEP) % CORE_FX_DIRECTIONS);
}

core_fx core_fx_length(core_fx dx, core_fx dy)
{
	const uint64_t across = unsigned_abs(dx);
	const uint64_t along = unsigned_abs(dy);
	const uint64_t square = (across * across) + (along * along);
	const uint64_t root = core_isqrt64(square);
	const bool past_half = square - (root * root) > root;
	return narrow((int64_t)(past_half ? root + 1U : root));
}
