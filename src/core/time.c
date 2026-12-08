#include "core/time.h"

#include <assert.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "core/ot_err.h"

static const int64_t k_ns_per_second = 1000000000;
static const int64_t k_ns_per_ms = 1000000;
static const int64_t k_seconds_per_day = 86400;
static const int64_t k_seconds_per_hour = 3600;
static const int64_t k_seconds_per_minute = 60;

/* Howard Hinnant's civil_from_days, with years starting on March 1. */
static const int64_t k_days_from_0000_03_01_to_epoch = 719468;
static const int64_t k_days_per_era = 146097;
static const int64_t k_years_per_era = 400;
static const int64_t k_days_per_year = 365;
static const int64_t k_days_per_4_years_less_1 = 1460;
static const int64_t k_days_per_century_less_1 = 36524;
static const int64_t k_years_per_leap = 4;
static const int64_t k_years_per_century = 100;
static const int64_t k_month_span_days = 153;
static const int64_t k_month_span_months = 5;
static const int64_t k_month_span_offset = 2;
static const int64_t k_months_from_march_to_december = 10;
static const int64_t k_march = 3;
static const int64_t k_months_per_year = 12;
static const int64_t k_february = 2;

typedef struct civil_date {
	int64_t year;
	int64_t month;
	int64_t day;
} civil_date;

static int64_t floor_div(int64_t n, int64_t d)
{
	const int64_t quotient = n / d;
	return (n % d != 0 && n < 0) ? quotient - 1 : quotient;
}

static int64_t floor_mod(int64_t n, int64_t d)
{
	const int64_t remainder = n % d;
	return remainder < 0 ? remainder + d : remainder;
}

static civil_date civil_from_days(int64_t days)
{
	const int64_t z = days + k_days_from_0000_03_01_to_epoch;
	const int64_t era = floor_div(z, k_days_per_era);
	const int64_t day_of_era = z - (era * k_days_per_era);
	const int64_t year_of_era = (day_of_era - (day_of_era / k_days_per_4_years_less_1) +
									(day_of_era / k_days_per_century_less_1) - (day_of_era / (k_days_per_era - 1))) /
		k_days_per_year;
	const int64_t day_of_year = day_of_era -
		((k_days_per_year * year_of_era) + (year_of_era / k_years_per_leap) - (year_of_era / k_years_per_century));
	const int64_t month_from_march = ((k_month_span_months * day_of_year) + k_month_span_offset) / k_month_span_days;
	const int64_t day =
		day_of_year - (((k_month_span_days * month_from_march) + k_month_span_offset) / k_month_span_months) + 1;
	const int64_t month = month_from_march < k_months_from_march_to_december
		? month_from_march + k_march
		: month_from_march + k_march - k_months_per_year;
	const int64_t year = year_of_era + (era * k_years_per_era) + (month <= k_february ? 1 : 0);
	return (civil_date){ year, month, day };
}

OT_MUST_USE ot_err core_time_from_unix(int64_t seconds, int64_t nanoseconds, core_utc *out)
{
	if (nanoseconds < 0 || nanoseconds >= k_ns_per_second) {
		return OT_ERR_CLOCK;
	}
	if (seconds > (INT64_MAX - nanoseconds) / k_ns_per_second || seconds < INT64_MIN / k_ns_per_second) {
		return OT_ERR_CLOCK;
	}
	*out = (seconds * k_ns_per_second) + nanoseconds;
	return OT_OK;
}

OT_MUST_USE ot_err core_time_now(core_utc *out)
{
	struct timespec now;
	if (timespec_get(&now, TIME_UTC) != TIME_UTC) {
		return OT_ERR_CLOCK;
	}
	return core_time_from_unix((int64_t)now.tv_sec, now.tv_nsec, out);
}

void core_time_format(core_utc t, char *buf, size_t len)
{
	assert(len >= CORE_TIME_TEXT_SIZE);
	const int64_t seconds = floor_div(t, k_ns_per_second);
	const int64_t ms = floor_mod(t, k_ns_per_second) / k_ns_per_ms;
	const int64_t second_of_day = floor_mod(seconds, k_seconds_per_day);
	const civil_date date = civil_from_days(floor_div(seconds, k_seconds_per_day));
	const int written = snprintf(buf, len,
		"%04" PRId64 "-%02" PRId64 "-%02" PRId64 "T%02" PRId64 ":%02" PRId64 ":%02" PRId64 ".%03" PRId64 "Z", date.year,
		date.month, date.day, second_of_day / k_seconds_per_hour,
		(second_of_day % k_seconds_per_hour) / k_seconds_per_minute, second_of_day % k_seconds_per_minute, ms);
	assert(written == CORE_TIME_TEXT_SIZE - 1);
}
