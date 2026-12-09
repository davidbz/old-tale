#ifndef CORE_FX_H
#define CORE_FX_H

#include <stdint.h>

/* Q16.16. Map positions are in tiles. */
typedef int32_t core_fx;

enum {
	CORE_FX_ONE = 65536,
};

/* A binary angle: 65536 is a full turn. Angle 0 points to -y (map north),
 * angles turn clockwise, and a unit at angle a steps by dx = sin a, dy = -cos a. */
typedef uint16_t core_angle;

enum {
	CORE_ANGLE_QUARTER_TURN = 16384,
	CORE_ANGLE_HALF_TURN = 32768,
	CORE_ANGLE_FULL_TURN = 65536,
	CORE_FX_DIRECTIONS = 32,
};

/* Each rounds once, to nearest and a half to even. The result must fit in core_fx, and the divisor must not be 0. */
core_fx core_fx_mul(core_fx a, core_fx b);
core_fx core_fx_div(core_fx a, core_fx b);
/* a × b / c */
core_fx core_fx_mul_div(core_fx a, core_fx b, core_fx c);

core_fx core_fx_sin(core_angle a);
core_fx core_fx_cos(core_angle a);
/* The nearest angle of the vector (dx, dy), which must not be (0, 0). */
core_angle core_fx_angle_of(core_fx dx, core_fx dy);
/* The shortest turn, -32768 to 32767, where positive turns clockwise. */
int32_t core_angle_delta(core_angle from, core_angle to);

/* The floor of the square root, exact for every input. */
uint32_t core_isqrt64(uint64_t n);
/* Rounded to nearest, like core_fx_mul. The length must fit in core_fx. */
core_fx core_fx_length(core_fx dx, core_fx dy);

/* The nearest of CORE_FX_DIRECTIONS sprite directions, 0 to 31, clockwise from north. */
int32_t core_fx_direction32(core_angle a);

#endif
