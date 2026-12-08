#ifndef CORE_LOG_H
#define CORE_LOG_H

#include <stddef.h>

#include "core/ot_err.h"
#include "core/time.h"

#define CORE_LOG_PRINTF(format_index, first_arg) __attribute__((format(printf, format_index, first_arg)))

enum {
	CORE_LOG_LINE_MAX = 512,
};

typedef enum core_log_level {
	CORE_LOG_DEBUG,
	CORE_LOG_INFO,
	CORE_LOG_WARN,
	CORE_LOG_ERROR,
} core_log_level;

typedef OT_MUST_USE ot_err (*core_log_sink)(void *ctx, const char *text, size_t len);

typedef struct core_log {
	core_log_level min_level;
	core_log_sink sink;
	void *sink_ctx;
	ot_err (*now)(core_utc *out);
} core_log;

/* Passes one line, such as `2026-12-08T10:00:00.000Z info message\n`, to the sink in a single call.
 * OT_ERR_LOG_LINE_TOO_LONG when the line, newline included, exceeds CORE_LOG_LINE_MAX bytes. */
OT_MUST_USE ot_err core_log_write(core_log *logger, core_log_level level, const char *fmt, ...) CORE_LOG_PRINTF(3, 4);

#endif
