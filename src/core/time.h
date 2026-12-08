#ifndef CORE_TIME_H
#define CORE_TIME_H

#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"

/* Nanoseconds since 1970-01-01T00:00:00Z. */
typedef int64_t core_utc;

enum {
	CORE_TIME_TEXT_SIZE = sizeof "YYYY-MM-DDTHH:MM:SS.mmmZ",
};

OT_MUST_USE ot_err core_time_now(core_utc *out);
/* OT_ERR_CLOCK unless 0 <= nanoseconds < 1e9 and the sum fits core_utc. */
OT_MUST_USE ot_err core_time_from_unix(int64_t seconds, int64_t nanoseconds, core_utc *out);
/* ISO 8601 with milliseconds, such as 2026-12-08T10:00:00.000Z. len is at least CORE_TIME_TEXT_SIZE. */
void core_time_format(core_utc t, char *buf, size_t len);

#endif
