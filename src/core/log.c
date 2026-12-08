#include "core/log.h"

#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#include "core/ot_err.h"
#include "core/time.h"

static const char *const k_level_names[] = {
	[CORE_LOG_DEBUG] = "debug",
	[CORE_LOG_INFO] = "info",
	[CORE_LOG_WARN] = "warn",
	[CORE_LOG_ERROR] = "error",
};

OT_MUST_USE ot_err core_log_write(core_log *logger, core_log_level level, const char *fmt, ...)
{
	assert(level >= CORE_LOG_DEBUG && level <= CORE_LOG_ERROR);
	if (level < logger->min_level) {
		return OT_OK;
	}
	core_utc now = 0;
	const ot_err err = logger->now(&now);
	if (err != OT_OK) {
		return err;
	}
	char stamp[CORE_TIME_TEXT_SIZE];
	core_time_format(now, stamp, sizeof stamp);
	char line[CORE_LOG_LINE_MAX];
	const int prefix_len = snprintf(line, sizeof line, "%s %s ", stamp, k_level_names[level]);
	assert(prefix_len > 0 && (size_t)prefix_len < sizeof line);
	const size_t room = sizeof line - (size_t)prefix_len;
	va_list args;
	va_start(args, fmt);
	const int message_len = vsnprintf(line + prefix_len, room, fmt, args);
	va_end(args);
	assert(message_len >= 0);
	if ((size_t)message_len >= room) {
		return OT_ERR_LOG_LINE_TOO_LONG;
	}
	const size_t newline_at = (size_t)prefix_len + (size_t)message_len;
	line[newline_at] = '\n';
	return logger->sink(logger->sink_ctx, line, newline_at + 1);
}
