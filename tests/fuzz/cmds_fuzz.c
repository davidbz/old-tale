#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "core/time.h"
#include "fuzz_target.h"
#include "ot_stream.h"
#include "sim/sim.h"

enum {
	SENTINEL_LINE = -7,
	MAX_INPUT_BYTES = 1024 * 1024,
	WRITTEN_SIZE = (2 * MAX_INPUT_BYTES) + 1,
};

static const ot_err k_errors[] = {
	OT_ERR_TBL_SYNTAX,
	OT_ERR_TBL_NUL,
	OT_ERR_TBL_CR,
	OT_ERR_TBL_NO_SECTION,
	OT_ERR_TBL_DUPLICATE_SECTION,
	OT_ERR_TBL_DUPLICATE_KEY,
	OT_ERR_TBL_FULL,
	OT_ERR_TBL_VALUE,
	OT_ERR_TBL_RANGE,
	OT_ERR_SIM_TABLE_UNKNOWN_SECTION,
	OT_ERR_SIM_TABLE_SECTION_NAME,
	OT_ERR_SIM_TABLE_UNKNOWN_KEY,
	OT_ERR_SIM_TABLE_MISSING_KEY,
	OT_ERR_SIM_TABLE_MISSING_SECTION,
	OT_ERR_SIM_TABLE_RANGE,
	OT_ERR_SIM_STREAM_VERSION,
	OT_ERR_SIM_STREAM_TABLES,
	OT_ERR_SIM_STREAM_TICK_ORDER,
	OT_ERR_SIM_STREAM_TICK_FULL,
	OT_ERR_SIM_COMMAND_KIND,
	OT_ERR_SIM_COMMAND_PLAYER,
	OT_ERR_SIM_COMMAND_ENTITY_COUNT,
	OT_ERR_SIM_SPAWN_UNIT_TYPE,
	OT_ERR_SIM_SPAWN_TARGET,
	OT_ERR_SIM_MOVE_TARGET,
};

typedef struct header_read {
	ot_err err;
	int32_t line;
} header_read;

typedef struct text_buf {
	char bytes[WRITTEN_SIZE];
	int32_t len;
} text_buf;

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "cmds_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool is_listed(ot_err err)
{
	for (size_t i = 0; i < sizeof k_errors / sizeof k_errors[0]; i++) {
		if (k_errors[i] == err) {
			return true;
		}
	}
	return false;
}

static void check_error(ot_err err, int32_t line, const uint8_t *data, size_t size)
{
	if (!is_listed(err)) {
		fail("a read returns only table, stream, and command errors", err);
	}
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	if (line < 1 || line > lines) {
		fail("an error names a line of the input", err);
	}
}

static bool is_text_in(core_str text, const uint8_t *data, size_t size)
{
	const uint8_t *start = (const uint8_t *)text.ptr;
	return (bool)(text.len > 0 && start >= data && start + text.len <= data + size);
}

static void check_header(const sim_stream_header *h, const uint8_t *data, size_t size)
{
	if (h->player_count < 1 || h->player_count > SIM_MAX_PLAYERS) {
		fail("the header has 1 to SIM_MAX_PLAYERS players", OT_OK);
	}
	if (!is_text_in(h->game, data, size) || !is_text_in(h->map, data, size) || !is_text_in(h->start, data, size)) {
		fail("the header's text is text of the input", OT_OK);
	}
	if (core_tbl_check_name(h->map) != OT_OK || h->start.len != CORE_TIME_TEXT_SIZE - 1) {
		fail("the header has a map name and a start time", OT_OK);
	}
}

static header_read read_header(ot_stream_store *s, const uint8_t *data, size_t size)
{
	ot_stream_store_init(s);
	header_read read = { .line = SENTINEL_LINE };
	memset(&s->header, OT_UNTOUCHED_BYTE, sizeof s->header);
	read.err = sim_stream_header_parse((const char *)data, (int32_t)size, &s->tbl, &s->header, &read.line);
	if (read.err != OT_OK) {
		check_error(read.err, read.line, data, size);
		if (!ot_is_untouched(&s->header, sizeof s->header)) {
			fail("an error leaves the header untouched", read.err);
		}
		return read;
	}
	if (read.line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", OT_OK);
	}
	check_header(&s->header, data, size);
	return read;
}

static void check_stream_failure(ot_err err, int32_t line, const header_read *header, const sim_stream *stream)
{
	if (header->err != OT_OK && (err != header->err || line != header->line)) {
		fail("the full read fails a bad header as the header read does", err);
	}
	if (stream->tick_count != 0 || stream->command_count != 0) {
		fail("an error leaves no ticks or commands", err);
	}
}

static void check_ticks(const sim_stream *stream)
{
	uint32_t next_first = 0;
	for (int32_t i = 0; i < stream->tick_count; i++) {
		const sim_stream_tick *tick = &stream->ticks[i];
		if (i > 0 && tick->tick <= stream->ticks[i - 1].tick) {
			fail("ticks increase", OT_OK);
		}
		if (tick->first != next_first || tick->count < 1 || tick->count > SIM_MAX_COMMANDS) {
			fail("a tick holds the next 1 to SIM_MAX_COMMANDS commands", OT_OK);
		}
		next_first += tick->count;
	}
	if (next_first != (uint32_t)stream->command_count) {
		fail("every command belongs to a tick", OT_OK);
	}
}

static void check_commands(const sim_stream *stream)
{
	const sim_stream_header *h = &stream->header;
	const sim_match match = {
		.seed = h->seed,
		.player_count = h->player_count,
		.cheats = h->cheats,
		.map = &k_ot_stream_map,
		.terrain = &k_ot_stream_terrain,
		.units = &k_ot_stream_units,
	};
	for (int32_t i = 0; i < stream->command_count; i++) {
		const ot_err err = sim_command_check(&stream->commands[i], &match);
		if (err != OT_OK) {
			fail("every command passes sim_command_check", err);
		}
	}
}

static void write_stream(const sim_stream *stream, text_buf *out)
{
	const ot_err err = sim_stream_write(stream, &k_ot_stream_units, out->bytes, WRITTEN_SIZE, &out->len);
	if (err != OT_OK) {
		fail("the writer fits in twice the input", err);
	}
}

static void check_round_trip(const sim_stream *read, size_t size)
{
	static ot_stream_store again;
	static text_buf first;
	static text_buf second;
	write_stream(read, &first);
	if ((size_t)first.len > size + (size_t)read->tick_count + 1) {
		fail("the writer adds only a blank line before each tick and a final newline", OT_OK);
	}
	ot_stream_store_init(&again);
	int32_t line = SENTINEL_LINE;
	const ot_err err = ot_stream_parse(&again, first.bytes, first.len, &line);
	if (err != OT_OK) {
		fail("the writer's output parses", err);
	}
	if (!ot_same_stream(read, &again.stream)) {
		fail("the writer's output parses to the same stream", OT_OK);
	}
	write_stream(&again.stream, &second);
	if (first.len != second.len || memcmp(first.bytes, second.bytes, (size_t)first.len) != 0) {
		fail("writing a stream read from the writer gives the same bytes", OT_OK);
	}
}

static void read_stream(ot_stream_store *s, const header_read *header, const uint8_t *data, size_t size)
{
	ot_stream_store_init(s);
	int32_t line = SENTINEL_LINE;
	const ot_err err = ot_stream_parse(s, (const char *)data, (int32_t)size, &line);
	if (err != OT_OK) {
		check_error(err, line, data, size);
		check_stream_failure(err, line, header, &s->stream);
		return;
	}
	if (line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", OT_OK);
	}
	if (header->err != OT_OK || !ot_same_header(&s->header, &s->stream.header)) {
		fail("the full read and the header read agree on the header", header->err);
	}
	check_ticks(&s->stream);
	check_commands(&s->stream);
	check_round_trip(&s->stream, size);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > MAX_INPUT_BYTES) {
		return 0;
	}
	static ot_stream_store s;
	const header_read header = read_header(&s, data, size);
	read_stream(&s, &header, data, size);
	return 0;
}
