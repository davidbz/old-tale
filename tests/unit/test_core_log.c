#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/log.h"
#include "core/ot_err.h"
#include "core/time.h"
#include "ot_test.h"

enum {
	CAPTURE_SIZE = 4 * CORE_LOG_LINE_MAX,
	UNIT_ID = 7,
};

static const core_utc k_2026_12_08_10h_ns = 1796724000LL * 1000000000LL;
static const char k_info_prefix[] = "2026-12-08T10:00:00.000Z info ";
static const size_t k_newline_len = 1;

typedef struct captured {
	char text[CAPTURE_SIZE];
	size_t len;
	size_t calls;
} captured;

static OT_MUST_USE ot_err fixed_clock(core_utc *out)
{
	*out = k_2026_12_08_10h_ns;
	return OT_OK;
}

static OT_MUST_USE ot_err broken_clock(core_utc *out)
{
	*out = k_2026_12_08_10h_ns;
	return OT_ERR_CLOCK;
}

static OT_MUST_USE ot_err capture(void *ctx, const char *text, size_t len)
{
	captured *out = ctx;
	if (len > sizeof out->text - out->len) {
		return OT_ERR_NO_MEMORY;
	}
	memcpy(out->text + out->len, text, len);
	out->len += len;
	out->calls++;
	return OT_OK;
}

static OT_MUST_USE ot_err refusing_sink(void *ctx, const char *text, size_t len)
{
	captured *out = ctx;
	(void)text;
	(void)len;
	out->calls++;
	return OT_ERR_PLATFORM;
}

static int expect_captured(const captured *got, const char *want)
{
	if (got->len != strlen(want) || memcmp(got->text, want, got->len) != 0) {
		(void)fprintf(stderr, "got \"%.*s\", want \"%s\"\n", (int)got->len, got->text, want);
		return 1;
	}
	return 0;
}

static int test_write_passes_utc_level_and_message_once_per_line(void)
{
	captured got = { 0 };
	core_log logger = { CORE_LOG_DEBUG, capture, &got, fixed_clock };
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_DEBUG, "unit %d", UNIT_ID), OT_OK);
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_INFO, "message"), OT_OK);
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_WARN, "%s", "rain"), OT_OK);
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_ERROR, "lost"), OT_OK);
	OT_EXPECT_EQ_I64((int64_t)got.calls, 4);
	return expect_captured(&got,
		"2026-12-08T10:00:00.000Z debug unit 7\n"
		"2026-12-08T10:00:00.000Z info message\n"
		"2026-12-08T10:00:00.000Z warn rain\n"
		"2026-12-08T10:00:00.000Z error lost\n");
}

static int test_write_below_the_minimum_does_nothing(void)
{
	captured got = { 0 };
	core_log logger = { CORE_LOG_WARN, capture, &got, broken_clock };
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_DEBUG, "skipped"), OT_OK);
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_INFO, "skipped"), OT_OK);
	OT_EXPECT_EQ_I64((int64_t)got.calls, 0);
	return 0;
}

static int test_write_returns_the_clock_error(void)
{
	captured got = { 0 };
	core_log logger = { CORE_LOG_INFO, capture, &got, broken_clock };
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_ERROR, "lost"), OT_ERR_CLOCK);
	OT_EXPECT_EQ_I64((int64_t)got.calls, 0);
	return 0;
}

static int test_write_returns_the_sink_error(void)
{
	captured got = { 0 };
	core_log logger = { CORE_LOG_INFO, refusing_sink, &got, fixed_clock };
	OT_EXPECT_EQ_I64(core_log_write(&logger, CORE_LOG_INFO, "message"), OT_ERR_PLATFORM);
	OT_EXPECT_EQ_I64((int64_t)got.calls, 1);
	return 0;
}

static int write_info_of_line_length(captured *got, size_t line_len)
{
	char filler[CORE_LOG_LINE_MAX + 1];
	memset(filler, 'x', sizeof filler);
	const size_t message_len = line_len - (sizeof k_info_prefix - 1) - k_newline_len;
	core_log logger = { CORE_LOG_INFO, capture, got, fixed_clock };
	return (int)core_log_write(&logger, CORE_LOG_INFO, "%.*s", (int)message_len, filler);
}

static int test_write_of_the_longest_line_succeeds(void)
{
	captured got = { 0 };
	OT_EXPECT_EQ_I64(write_info_of_line_length(&got, CORE_LOG_LINE_MAX), OT_OK);
	OT_EXPECT_EQ_I64((int64_t)got.len, CORE_LOG_LINE_MAX);
	OT_EXPECT(memcmp(got.text, k_info_prefix, sizeof k_info_prefix - 1) == 0);
	OT_EXPECT(got.text[CORE_LOG_LINE_MAX - 2] == 'x');
	OT_EXPECT(got.text[CORE_LOG_LINE_MAX - 1] == '\n');
	return 0;
}

static int test_write_of_a_longer_line_fails(void)
{
	captured got = { 0 };
	OT_EXPECT_EQ_I64(write_info_of_line_length(&got, CORE_LOG_LINE_MAX + 1), OT_ERR_LOG_LINE_TOO_LONG);
	OT_EXPECT_EQ_I64((int64_t)got.calls, 0);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_write_passes_utc_level_and_message_once_per_line),
	OT_TEST_CASE(test_write_below_the_minimum_does_nothing),
	OT_TEST_CASE(test_write_returns_the_clock_error),
	OT_TEST_CASE(test_write_returns_the_sink_error),
	OT_TEST_CASE(test_write_of_the_longest_line_succeeds),
	OT_TEST_CASE(test_write_of_a_longer_line_fails),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
