#include "core/rng.h"

#include <assert.h>
#include <stdint.h>

static const uint64_t k_multiplier = 6364136223846793005ULL;
static const uint32_t k_xorshift = 18U;
static const uint32_t k_output_shift = 27U;
static const uint32_t k_rotate_shift = 59U;
static const uint32_t k_rotate_mask = 31U;

void core_rng_seed(core_rng *rng, uint64_t seed, uint64_t stream)
{
	rng->state = 0;
	rng->inc = (stream << 1U) | 1U;
	(void)core_rng_next(rng);
	rng->state += seed;
	(void)core_rng_next(rng);
}

uint32_t core_rng_next(core_rng *rng)
{
	const uint64_t old = rng->state;
	rng->state = (old * k_multiplier) + rng->inc;
	const uint32_t xorshifted = (uint32_t)(((old >> k_xorshift) ^ old) >> k_output_shift);
	const uint32_t rotation = (uint32_t)(old >> k_rotate_shift);
	return (xorshifted >> rotation) | (xorshifted << ((0U - rotation) & k_rotate_mask));
}

uint32_t core_rng_below(core_rng *rng, uint32_t bound)
{
	assert(bound > 0);
	const uint32_t threshold = (0U - bound) % bound;
	for (;;) {
		const uint32_t r = core_rng_next(rng);
		if (r >= threshold) {
			return r % bound;
		}
	}
}
