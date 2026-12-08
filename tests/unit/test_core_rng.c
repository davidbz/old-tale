#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/rng.h"
#include "ot_test.h"

enum {
	DEMO_SEED = 42,
	DEMO_STREAM = 54,
	COIN_SIDES = 2,
	DIE_SIDES = 6,
	THIRDS = 3,
	SAMPLES = 300000,
	SAMPLE_SEED = 7,
};

static const uint32_t k_demo_outputs[] = {
	0xa15c02b7U,
	0x7b47f409U,
	0xba1d3330U,
	0x83d2f293U,
	0xbfa4784bU,
	0xcbed606eU,
};
static const char k_demo_coins[] = "HHTTTHTHHHTHTTTHHHHHTTTHHHTHTHTHTTHTTTHHHHHHTTTTHHTTTTTHTTTTTTTHT";
static const char k_demo_rolls[] = "341122324324335231315141564662633";
/* Plain modulo maps twice as much of the 32-bit range onto [0, 2^30) as onto each other third. */
static const uint32_t k_biased_bound = 0xC0000000U;
static const uint32_t k_third_of_biased_bound = 0x40000000U;
static const int64_t k_third_tolerance = 2000;

static int test_seed_42_54_matches_the_pcg32_demo_outputs(void)
{
	core_rng rng;
	core_rng_seed(&rng, DEMO_SEED, DEMO_STREAM);
	for (size_t i = 0; i < OT_TEST_COUNT(k_demo_outputs); i++) {
		OT_EXPECT_EQ_I64(core_rng_next(&rng), k_demo_outputs[i]);
	}
	return 0;
}

static int test_seed_42_54_matches_the_pcg32_demo_coins_and_rolls(void)
{
	core_rng rng;
	core_rng_seed(&rng, DEMO_SEED, DEMO_STREAM);
	for (size_t i = 0; i < OT_TEST_COUNT(k_demo_outputs); i++) {
		(void)core_rng_next(&rng);
	}
	char coins[sizeof k_demo_coins] = { 0 };
	for (size_t i = 0; i < sizeof k_demo_coins - 1; i++) {
		coins[i] = core_rng_below(&rng, COIN_SIDES) == 1 ? 'H' : 'T';
	}
	char rolls[sizeof k_demo_rolls] = { 0 };
	for (size_t i = 0; i < sizeof k_demo_rolls - 1; i++) {
		rolls[i] = (char)('1' + core_rng_below(&rng, DIE_SIDES));
	}
	OT_EXPECT(strcmp(coins, k_demo_coins) == 0);
	OT_EXPECT(strcmp(rolls, k_demo_rolls) == 0);
	return 0;
}

static int test_same_seed_gives_the_same_sequence(void)
{
	core_rng a;
	core_rng b;
	core_rng_seed(&a, SAMPLE_SEED, DEMO_STREAM);
	core_rng_seed(&b, SAMPLE_SEED, DEMO_STREAM);
	for (int32_t i = 0; i < SAMPLES; i++) {
		OT_EXPECT_EQ_I64(core_rng_next(&a), core_rng_next(&b));
	}
	return 0;
}

static int test_below_is_in_range_and_unbiased(void)
{
	core_rng rng;
	core_rng_seed(&rng, SAMPLE_SEED, DEMO_STREAM);
	int64_t in_first_third = 0;
	for (int32_t i = 0; i < SAMPLES; i++) {
		const uint32_t r = core_rng_below(&rng, k_biased_bound);
		OT_EXPECT(r < k_biased_bound);
		in_first_third += r < k_third_of_biased_bound ? 1 : 0;
	}
	OT_EXPECT(in_first_third > (SAMPLES / THIRDS) - k_third_tolerance);
	OT_EXPECT(in_first_third < (SAMPLES / THIRDS) + k_third_tolerance);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_seed_42_54_matches_the_pcg32_demo_outputs),
	OT_TEST_CASE(test_seed_42_54_matches_the_pcg32_demo_coins_and_rolls),
	OT_TEST_CASE(test_same_seed_gives_the_same_sequence),
	OT_TEST_CASE(test_below_is_in_range_and_unbiased),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
