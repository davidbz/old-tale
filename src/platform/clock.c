#include "platform/clock.h"

#include <assert.h>
#include <stdint.h>

static const uint64_t k_ns_per_second = 1000000000U;

uint64_t plat_units_from_ns(uint64_t elapsed_ns, uint32_t *carry)
{
	assert(*carry < k_ns_per_second);
	const uint64_t whole_seconds = elapsed_ns / k_ns_per_second;
	const uint64_t fraction = ((elapsed_ns % k_ns_per_second) * PLAT_UNITS_PER_SECOND) + *carry;
	*carry = (uint32_t)(fraction % k_ns_per_second);
	return (whole_seconds * PLAT_UNITS_PER_SECOND) + (fraction / k_ns_per_second);
}

plat_frame_time plat_frame_time_advance(uint32_t alpha, uint64_t units)
{
	assert(alpha < PLAT_UNITS_PER_TICK);
	const uint64_t total = alpha + units;
	uint64_t steps = total / PLAT_UNITS_PER_TICK;
	if (steps > PLAT_MAX_STEPS_PER_FRAME) {
		steps = PLAT_MAX_STEPS_PER_FRAME;
	}
	return (plat_frame_time){ .steps = (uint32_t)steps, .alpha = (uint32_t)(total % PLAT_UNITS_PER_TICK) };
}
