#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "platform/args.h"

/* A max_frames value that no test parses, to show *out was left untouched. */
enum { UNTOUCHED = 7 };

#define ARGC(argv) ((int)(sizeof(argv) / sizeof((argv)[0])))

/* Parses argv and expects OT_ERR_ARGS, with *out left as it was. */
static int expect_rejected(int argc, const char *const *argv)
{
	plat_args args = { .max_frames = UNTOUCHED };
	OT_EXPECT_EQ_I64(plat_args_parse(argc, argv, &args), OT_ERR_ARGS);
	OT_EXPECT_EQ_I64(args.max_frames, UNTOUCHED);
	return 0;
}

static int test_no_flags_runs_until_quit(void)
{
	const char *const argv[] = { "sandbox" };
	plat_args args = { .max_frames = UNTOUCHED };
	OT_EXPECT_EQ_I64(plat_args_parse(ARGC(argv), argv, &args), OT_OK);
	OT_EXPECT_EQ_I64(args.max_frames, 0);
	return 0;
}

static int test_empty_argv_runs_until_quit(void)
{
	plat_args args = { .max_frames = UNTOUCHED };
	OT_EXPECT_EQ_I64(plat_args_parse(0, NULL, &args), OT_OK);
	OT_EXPECT_EQ_I64(args.max_frames, 0);
	return 0;
}

static int test_max_frames_is_parsed(void)
{
	const char *const argv[] = { "sandbox", "--max-frames", "120" };
	plat_args args = { .max_frames = 0 };
	OT_EXPECT_EQ_I64(plat_args_parse(ARGC(argv), argv, &args), OT_OK);
	OT_EXPECT_EQ_I64(args.max_frames, 120);
	return 0;
}

static int test_max_frames_accepts_uint32_max(void)
{
	const char *const argv[] = { "sandbox", "--max-frames", "4294967295" };
	plat_args args = { .max_frames = 0 };
	OT_EXPECT_EQ_I64(plat_args_parse(ARGC(argv), argv, &args), OT_OK);
	OT_EXPECT_EQ_I64(args.max_frames, UINT32_MAX);
	return 0;
}

static int test_unknown_flag_is_rejected(void)
{
	const char *const argv[] = { "sandbox", "--fullscreen" };
	return expect_rejected(ARGC(argv), argv);
}

static int test_missing_value_is_rejected(void)
{
	const char *const argv[] = { "sandbox", "--max-frames" };
	return expect_rejected(ARGC(argv), argv);
}

static int test_repeated_flag_is_rejected(void)
{
	const char *const argv[] = { "sandbox", "--max-frames", "1", "--max-frames", "2" };
	return expect_rejected(ARGC(argv), argv);
}

static int test_bad_numbers_are_rejected(void)
{
	static const char *const k_bad[] = {
		"",
		"0",
		"010",
		"-1",
		"+1",
		" 1",
		"1 ",
		"1x",
		"x",
		"4294967296",
		"99999999999",
	};
	for (size_t i = 0; i < sizeof(k_bad) / sizeof(k_bad[0]); i++) {
		const char *const argv[] = { "sandbox", "--max-frames", k_bad[i] };
		if (expect_rejected(ARGC(argv), argv) != 0) {
			(void)fprintf(stderr, "accepted bad value \"%s\"\n", k_bad[i]);
			return 1;
		}
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_no_flags_runs_until_quit),
	OT_TEST_CASE(test_empty_argv_runs_until_quit),
	OT_TEST_CASE(test_max_frames_is_parsed),
	OT_TEST_CASE(test_max_frames_accepts_uint32_max),
	OT_TEST_CASE(test_unknown_flag_is_rejected),
	OT_TEST_CASE(test_missing_value_is_rejected),
	OT_TEST_CASE(test_repeated_flag_is_rejected),
	OT_TEST_CASE(test_bad_numbers_are_rejected),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
