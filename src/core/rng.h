#ifndef CORE_RNG_H
#define CORE_RNG_H

#include <stdint.h>

/* PCG32 (XSH RR). inc is always odd. */
typedef struct core_rng {
	uint64_t state;
	uint64_t inc;
} core_rng;

void core_rng_seed(core_rng *rng, uint64_t seed, uint64_t stream);
uint32_t core_rng_next(core_rng *rng);
/* Uniform in [0, bound), with no modulo bias. bound must not be 0. */
uint32_t core_rng_below(core_rng *rng, uint32_t bound);

#endif
