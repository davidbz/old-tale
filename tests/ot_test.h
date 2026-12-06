/*
 * ot_test.h: the project's test harness.
 *
 * A test is a function `static int name(void)` that returns 0 when it passes.
 * OT_EXPECT and OT_EXPECT_EQ_I64 return 1 from that function on the first
 * failure, after printing the file, the line, and the expression.
 *
 *	static int test_adds(void)
 *	{
 *		OT_EXPECT_EQ_I64(2 + 2, 4);
 *		return 0;
 *	}
 *
 *	static const ot_test_case k_tests[] = { OT_TEST_CASE(test_adds) };
 *
 *	int main(void)
 *	{
 *		return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
 *	}
 *
 * Each test file builds one executable, registered with ot_add_test() in CMake.
 */
#ifndef OT_TEST_H
#define OT_TEST_H

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct ot_test_case {
	const char *name;
	int (*fn)(void);
} ot_test_case;

#define OT_TEST_CASE(fn) { #fn, fn }
#define OT_TEST_COUNT(cases) (sizeof(cases) / sizeof((cases)[0]))

#define OT_EXPECT(cond) \
	do { \
		if (!(cond)) { \
			(void)fprintf(stderr, "%s:%d: expected %s\n", __FILE__, __LINE__, #cond); \
			return 1; \
		} \
	} while (0)

#define OT_EXPECT_EQ_I64(actual, expected) \
	do { \
		/* No casts: -Wconversion and -Wsign-conversion then reject a float \
		 * or a uint64_t argument at the call site. */ \
		const int64_t ot_actual_ = (actual); \
		const int64_t ot_expected_ = (expected); \
		if (ot_actual_ != ot_expected_) { \
			(void)fprintf(stderr, "%s:%d: expected %s == %s, got %" PRId64 " and %" PRId64 "\n", __FILE__, __LINE__, \
				#actual, #expected, ot_actual_, ot_expected_); \
			return 1; \
		} \
	} while (0)

/* Runs every case in order and stops at the first failure. Returns the exit
 * code for main(): 0 when every case passed, 1 otherwise. */
static inline int ot_test_run(const ot_test_case *cases, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		if (cases[i].fn() != 0) {
			(void)fprintf(stderr, "FAIL %s\n", cases[i].name);
			return 1;
		}
		(void)printf("PASS %s\n", cases[i].name);
	}
	return 0;
}

#endif
