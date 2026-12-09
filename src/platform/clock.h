#ifndef PLAT_CLOCK_H
#define PLAT_CLOCK_H

#include <stdint.h>

/* Time counts in units of 1/1200 s, the smallest unit that divides both a 60 Hz frame and a 20 Hz tick. */
enum {
	PLAT_UNITS_PER_SECOND = 1200,
	PLAT_UNITS_PER_FRAME = 20,
	PLAT_UNITS_PER_TICK = 60,
	PLAT_MAX_STEPS_PER_FRAME = 5,
};

/* A frame's sim steps, and alpha, the units since the last step, from 0 to PLAT_UNITS_PER_TICK - 1. */
typedef struct plat_frame_time {
	uint32_t steps;
	uint32_t alpha;
} plat_frame_time;

/* Converts elapsed nanoseconds to whole units. *carry holds the leftover fraction of a unit, in units of 1e-9, from
 * one call to the next, so the units of several calls add up to those of their total time. */
uint64_t plat_units_from_ns(uint64_t elapsed_ns, uint32_t *carry);

/* Adds units to the alpha of the last frame. Past PLAT_MAX_STEPS_PER_FRAME steps, the whole ticks left are dropped,
 * so a stall slows the game instead of making it catch up. */
plat_frame_time plat_frame_time_advance(uint32_t alpha, uint64_t units);

#endif
