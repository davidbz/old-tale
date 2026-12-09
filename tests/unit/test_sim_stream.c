#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "ot_stream.h"
#include "ot_test.h"
#include "sim/sim.h"

enum {
	TEXT_SIZE = 32768,
	STOP_TEXT_SIZE = 96,
	UNTOUCHED_LINE = -7,
	BASE_TICKS = 3,
	BASE_COMMANDS = 5,
	MOVE_TICK = 40,
	STOP_FIELDS = 3,
	BASE_PLAYERS = 2,
	EDGE_COMMANDS = 2,
	LAST_INDEX = SIM_MAX_ENTITIES - 1,
	LAST_GENERATION = UINT16_MAX,
	HEADER_LINE = 1,
	VERSION_LINE = 2,
	GAME_LINE = 3,
	TABLES_LINE = 4,
	MAP_LINE = 5,
	SEED_LINE = 6,
	PLAYERS_LINE = 7,
	CHEATS_LINE = 8,
	START_LINE = 9,
	AFTER_HEADER_LINE = 10,
	SPAWN_TICK_LINE = 11,
	SPAWN_PLAYER_LINE = 12,
	SPAWN_KIND_LINE = 13,
	SPAWN_UNIT_LINE = 14,
	SPAWN_TARGET_LINE = 15,
	MOVE_PLAYER_LINE = 22,
	MOVE_KIND_LINE = 23,
	MOVE_UNITS_LINE = 24,
	MOVE_TARGET_LINE = 25,
	STOP_PLAYER_LINE = 26,
	DESTROY_TICK_LINE = 30,
	DESTROY_PLAYER_LINE = 31,
	DESTROY_UNITS_LINE = 33,
	APPENDED_TICK_LINE = 35,
};

#define HANDLE(index, gen) { ((uint32_t)(gen) << (uint32_t)SIM_ENTITY_GENERATION_SHIFT) | (uint32_t)(index) }

static const char *const k_lines[] = {
	"[stream]",
	"version = 1",
	"game = 0.1.0",
	"tables = 1ef4f2618dcff100",
	"map = field",
	"seed = 000000000000002a",
	"players = 2",
	"cheats = 1",
	"start = 2026-12-09T10:00:00.000Z",
	"",
	"[tick 0]",
	"c0_player = 0",
	"c0_kind = spawn",
	"c0_unit = light_tank",
	"c0_target = 1 2",
	"c1_player = 1",
	"c1_kind = spawn",
	"c1_unit = rifleman",
	"c1_target = 6 4",
	"",
	"[tick 40]",
	"c0_player = 0",
	"c0_kind = move",
	"c0_units = 0:1 2:3",
	"c0_target = 7 5",
	"c1_player = 1",
	"c1_kind = stop",
	"c1_units = 1:1",
	"",
	"[tick 41]",
	"c0_player = 1",
	"c0_kind = destroy",
	"c0_units = 1:1",
};

typedef struct text_buf {
	char bytes[TEXT_SIZE];
	int32_t len;
} text_buf;

static void append(text_buf *t, const char *piece)
{
	const size_t n = strlen(piece);
	assert((size_t)t->len + n < sizeof t->bytes);
	memcpy(t->bytes + t->len, piece, n);
	t->len += (int32_t)n;
	t->bytes[t->len] = '\0';
}

/* The base text with one line replaced, or removed when replacement is NULL, and after added at the end. */
static void build(text_buf *t, int32_t changed_line, const char *replacement, const char *after)
{
	t->len = 0;
	for (int32_t i = 0; i < (int32_t)OT_TEST_COUNT(k_lines); i++) {
		const bool changed = (bool)(i + 1 == changed_line);
		if (changed && replacement == NULL) {
			continue;
		}
		append(t, changed ? replacement : k_lines[i]);
		append(t, "\n");
	}
	append(t, after);
}

static ot_err parse_header(ot_stream_store *s, const text_buf *t, int32_t *line)
{
	return sim_stream_header_parse(t->bytes, t->len, &s->tbl, &s->header, line);
}

static ot_err parse(ot_stream_store *s, const text_buf *t, int32_t *line)
{
	return ot_stream_parse(s, t->bytes, t->len, line);
}

static const sim_command k_base_commands[BASE_COMMANDS] = {
	{ .player = 0, .kind = SIM_CMD_SPAWN, .unit_type = 0, .target_x = 1, .target_y = 2 },
	{ .player = 1, .kind = SIM_CMD_SPAWN, .unit_type = 1, .target_x = 6, .target_y = 4 },
	{
		.player = 0,
		.kind = SIM_CMD_MOVE,
		.entity_count = 2,
		.entities = { HANDLE(0, 1), HANDLE(2, 3) },
		.target_x = 7,
		.target_y = 5,
	},
	{ .player = 1, .kind = SIM_CMD_STOP, .entity_count = 1, .entities = { HANDLE(1, 1) } },
	{ .player = 1, .kind = SIM_CMD_DESTROY, .entity_count = 1, .entities = { HANDLE(1, 1) } },
};
static const uint64_t k_base_tables = 0x1ef4f2618dcff100ULL;
static const uint64_t k_base_seed = 0x2aU;
static const uint64_t k_edge_seed = 0xfedcba9876543210ULL;
static const sim_stream_tick k_base_ticks[BASE_TICKS] = { { 0, 0, 2 }, { MOVE_TICK, 2, 2 }, { MOVE_TICK + 1, 4, 1 } };

static bool is_base_header(const sim_stream_header *h)
{
	return (bool)(core_str_eq(h->game, "0.1.0") && core_str_eq(h->map, "field") &&
		core_str_eq(h->start, "2026-12-09T10:00:00.000Z") && h->tables == k_base_tables && h->seed == k_base_seed &&
		h->player_count == BASE_PLAYERS && h->cheats);
}

static bool is_base_stream(const sim_stream *stream)
{
	bool same = (bool)(is_base_header(&stream->header) && stream->tick_count == BASE_TICKS &&
		stream->command_count == BASE_COMMANDS);
	for (int32_t i = 0; same && i < BASE_TICKS; i++) {
		const sim_stream_tick *tick = &stream->ticks[i];
		same = (bool)(tick->tick == k_base_ticks[i].tick && tick->first == k_base_ticks[i].first &&
			tick->count == k_base_ticks[i].count);
	}
	for (int32_t i = 0; same && i < BASE_COMMANDS; i++) {
		same = ot_same_command(&stream->commands[i], &k_base_commands[i]);
	}
	return same;
}

static int test_a_header_reads_alone(void)
{
	static ot_stream_store s;
	static text_buf t;
	ot_stream_store_init(&s);
	build(&t, 0, NULL, "");
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse_header(&s, &t, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	OT_EXPECT(is_base_header(&s.header));
	return 0;
}

static int test_a_stream_reads_to_its_header_and_commands(void)
{
	static ot_stream_store s;
	static text_buf t;
	ot_stream_store_init(&s);
	build(&t, 0, NULL, "");
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	OT_EXPECT(is_base_stream(&s.stream));
	return 0;
}

static const char k_start_key[] = "start = ";
static const char *const k_start_bounds[] = { "start = 0000-01-01T00:00:00.000Z", "start = 9999-12-31T23:59:59.999Z" };

static int test_a_start_time_takes_each_field_at_its_bounds(void)
{
	static ot_stream_store s;
	static text_buf t;
	for (size_t i = 0; i < OT_TEST_COUNT(k_start_bounds); i++) {
		ot_stream_store_init(&s);
		build(&t, START_LINE, k_start_bounds[i], "");
		int32_t line = UNTOUCHED_LINE;
		OT_EXPECT_EQ_I64(parse_header(&s, &t, &line), OT_OK);
		OT_EXPECT(core_str_eq(s.header.start, k_start_bounds[i] + strlen(k_start_key)));
	}
	return 0;
}

typedef struct bad_case {
	int32_t changed_line;
	const char *replacement;
	const char *after;
	ot_err err;
	int32_t line;
} bad_case;

/* Both reads fail these alike. */
static const bad_case k_bad_headers[] = {
	{ VERSION_LINE, "version = 2", "", OT_ERR_SIM_STREAM_VERSION, VERSION_LINE },
	{ VERSION_LINE, "version = one", "", OT_ERR_TBL_VALUE, VERSION_LINE },
	{ MAP_LINE, "colour = red", "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, MAP_LINE },
	{ GAME_LINE, NULL, "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, GAME_LINE },
	{ START_LINE, NULL, "", OT_ERR_SIM_TABLE_MISSING_KEY, HEADER_LINE },
	{ START_LINE, "start = 2026-12-09T10:00:00.000Z\nmode = 1", "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, AFTER_HEADER_LINE },
	{ TABLES_LINE, "tables = 0123456789abcde", "", OT_ERR_TBL_VALUE, TABLES_LINE },
	{ TABLES_LINE, "tables = 0123456789ABCDEF", "", OT_ERR_TBL_VALUE, TABLES_LINE },
	{ MAP_LINE, "map = Field", "", OT_ERR_TBL_VALUE, MAP_LINE },
	{ SEED_LINE, "seed = 42", "", OT_ERR_TBL_VALUE, SEED_LINE },
	{ SEED_LINE, "sead = 000000000000002a", "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, SEED_LINE },
	{ PLAYERS_LINE, "players = 0", "", OT_ERR_SIM_TABLE_RANGE, PLAYERS_LINE },
	{ PLAYERS_LINE, "players = 5", "", OT_ERR_SIM_TABLE_RANGE, PLAYERS_LINE },
	{ CHEATS_LINE, "cheats = 2", "", OT_ERR_SIM_TABLE_RANGE, CHEATS_LINE },
	{ START_LINE, "start = 2026-12-09 10:00:00.000Z", "", OT_ERR_TBL_VALUE, START_LINE },
	{ START_LINE, "start = 2026-12-09T10:00:00Z", "", OT_ERR_TBL_VALUE, START_LINE },
	{ START_LINE, "start = 2026-99-99T99:99:99.999Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-00-09T10:00:00.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-13-09T10:00:00.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-12-00T10:00:00.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-12-32T10:00:00.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-12-09T24:00:00.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-12-09T10:60:00.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ START_LINE, "start = 2026-12-09T10:00:60.000Z", "", OT_ERR_SIM_TABLE_RANGE, START_LINE },
	{ HEADER_LINE, "[stream main]", "", OT_ERR_SIM_TABLE_SECTION_NAME, HEADER_LINE },
	{ HEADER_LINE, "[match]", "", OT_ERR_SIM_TABLE_MISSING_SECTION, HEADER_LINE },
	{ DESTROY_TICK_LINE, "[tick 40]", "", OT_ERR_TBL_DUPLICATE_SECTION, DESTROY_TICK_LINE },
	{ MOVE_KIND_LINE, "c0_kind=move", "", OT_ERR_TBL_SYNTAX, MOVE_KIND_LINE },
};

/* Only the full read fails these. */
static const bad_case k_bad_ticks[] = {
	{ TABLES_LINE, "tables = 0123456789abcdef", "", OT_ERR_SIM_STREAM_TABLES, TABLES_LINE },
	{ SPAWN_TICK_LINE, "[tick]", "", OT_ERR_SIM_TABLE_SECTION_NAME, SPAWN_TICK_LINE },
	{ SPAWN_TICK_LINE, "[tick zero]", "", OT_ERR_TBL_VALUE, SPAWN_TICK_LINE },
	{ SPAWN_TICK_LINE, "[tick 4294967296]", "", OT_ERR_SIM_TABLE_RANGE, SPAWN_TICK_LINE },
	{ SPAWN_TICK_LINE, "[order 0]", "", OT_ERR_SIM_TABLE_UNKNOWN_SECTION, SPAWN_TICK_LINE },
	{ DESTROY_TICK_LINE, "[tick 39]", "", OT_ERR_SIM_STREAM_TICK_ORDER, DESTROY_TICK_LINE },
	{ 0, NULL, "\n[tick 50]\n", OT_ERR_SIM_TABLE_MISSING_KEY, APPENDED_TICK_LINE },
	{ DESTROY_UNITS_LINE, NULL, "", OT_ERR_SIM_TABLE_MISSING_KEY, DESTROY_TICK_LINE },
	{ SPAWN_KIND_LINE, "c0_kind = jump", "", OT_ERR_SIM_COMMAND_KIND, SPAWN_KIND_LINE },
	{ SPAWN_UNIT_LINE, "c0_unit = heavy_tank", "", OT_ERR_SIM_SPAWN_UNIT_TYPE, SPAWN_UNIT_LINE },
	{ SPAWN_PLAYER_LINE, "c0_player = 256", "", OT_ERR_SIM_TABLE_RANGE, SPAWN_PLAYER_LINE },
	{ SPAWN_PLAYER_LINE, "c0_player = 2", "", OT_ERR_SIM_COMMAND_PLAYER, SPAWN_PLAYER_LINE },
	{ SPAWN_TARGET_LINE, "c0_target = 8 2", "", OT_ERR_SIM_SPAWN_TARGET, SPAWN_PLAYER_LINE },
	{ SPAWN_TARGET_LINE, "c0_target = 1", "", OT_ERR_TBL_VALUE, SPAWN_TARGET_LINE },
	{ SPAWN_TARGET_LINE, "c0_target = 1 256", "", OT_ERR_SIM_TABLE_RANGE, SPAWN_TARGET_LINE },
	{ MOVE_UNITS_LINE, "c0_units = 0:1 2", "", OT_ERR_TBL_VALUE, MOVE_UNITS_LINE },
	{ MOVE_UNITS_LINE, "c0_units = 0:1  2:3", "", OT_ERR_TBL_VALUE, MOVE_UNITS_LINE },
	{ MOVE_UNITS_LINE, "c0_units = 4096:1", "", OT_ERR_SIM_TABLE_RANGE, MOVE_UNITS_LINE },
	{ MOVE_UNITS_LINE, "c0_units = 0:0", "", OT_ERR_SIM_TABLE_RANGE, MOVE_UNITS_LINE },
	{ MOVE_UNITS_LINE, "c0_units = 0:65536", "", OT_ERR_SIM_TABLE_RANGE, MOVE_UNITS_LINE },
	{ MOVE_UNITS_LINE, "c0_unit = light_tank", "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, MOVE_UNITS_LINE },
	{ MOVE_TARGET_LINE, "c0_target = 7 6", "", OT_ERR_SIM_MOVE_TARGET, MOVE_PLAYER_LINE },
	{ STOP_PLAYER_LINE, "c2_player = 1", "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, STOP_PLAYER_LINE },
};

static int report(const char *read, size_t i, ot_err got, int32_t line, const bad_case *c)
{
	(void)fprintf(stderr, "%s, case %zu: got %s at line %d, expected %s at line %d\n", read, i, ot_err_str(got),
		(int)line, ot_err_str(c->err), (int)c->line);
	return 1;
}

static int expect_header_fails(ot_stream_store *s, const text_buf *t, const bad_case *c, size_t i)
{
	memset(&s->header, OT_UNTOUCHED_BYTE, sizeof s->header);
	int32_t line = UNTOUCHED_LINE;
	const ot_err got = parse_header(s, t, &line);
	if (got != c->err || line != c->line || !ot_is_untouched(&s->header, sizeof s->header)) {
		return report("header", i, got, line, c);
	}
	return 0;
}

static int expect_stream_fails(ot_stream_store *s, const text_buf *t, const bad_case *c, size_t i)
{
	int32_t line = UNTOUCHED_LINE;
	const ot_err got = parse(s, t, &line);
	if (got != c->err || line != c->line || s->stream.tick_count != 0 || s->stream.command_count != 0) {
		return report("stream", i, got, line, c);
	}
	return 0;
}

static int test_each_bad_header_names_its_error_and_line(void)
{
	static ot_stream_store s;
	static text_buf t;
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_headers); i++) {
		const bad_case *c = &k_bad_headers[i];
		ot_stream_store_init(&s);
		build(&t, c->changed_line, c->replacement, c->after);
		OT_EXPECT_EQ_I64(expect_header_fails(&s, &t, c, i), 0);
		OT_EXPECT_EQ_I64(expect_stream_fails(&s, &t, c, i), 0);
	}
	return 0;
}

static int test_each_bad_tick_names_its_error_and_line(void)
{
	static ot_stream_store s;
	static text_buf t;
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_ticks); i++) {
		const bad_case *c = &k_bad_ticks[i];
		ot_stream_store_init(&s);
		build(&t, c->changed_line, c->replacement, c->after);
		int32_t line = UNTOUCHED_LINE;
		OT_EXPECT_EQ_I64(parse_header(&s, &t, &line), OT_OK);
		OT_EXPECT_EQ_I64(expect_stream_fails(&s, &t, c, i), 0);
	}
	return 0;
}

static int test_an_empty_stream_has_no_header(void)
{
	static ot_stream_store s;
	static text_buf t;
	ot_stream_store_init(&s);
	t.len = 0;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse_header(&s, &t, &line), OT_ERR_SIM_TABLE_MISSING_SECTION);
	OT_EXPECT_EQ_I64(line, HEADER_LINE);
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_ERR_SIM_TABLE_MISSING_SECTION);
	OT_EXPECT_EQ_I64(line, HEADER_LINE);
	return 0;
}

static int test_a_full_caller_array_fails_at_the_tick_or_command_that_misses_it(void)
{
	static ot_stream_store s;
	static text_buf t;
	build(&t, 0, NULL, "");
	int32_t line = UNTOUCHED_LINE;
	ot_stream_store_init(&s);
	s.stream.tick_capacity = BASE_TICKS - 1;
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_ERR_TBL_FULL);
	OT_EXPECT_EQ_I64(line, DESTROY_TICK_LINE);
	ot_stream_store_init(&s);
	s.stream.command_capacity = BASE_COMMANDS - 1;
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_ERR_TBL_FULL);
	OT_EXPECT_EQ_I64(line, DESTROY_PLAYER_LINE);
	return 0;
}

static void append_stop(text_buf *t, int32_t index, const char *units)
{
	char stop[STOP_TEXT_SIZE];
	(void)snprintf(
		stop, sizeof stop, "c%d_player = 0\nc%d_kind = stop\nc%d_units = ", (int)index, (int)index, (int)index);
	append(t, stop);
	append(t, units);
	append(t, "\n");
}

static void build_tick_of_stops(text_buf *t, int32_t stops, int32_t handles)
{
	t->len = 0;
	for (int32_t i = 0; i < SPAWN_TICK_LINE; i++) {
		append(t, k_lines[i]);
		append(t, "\n");
	}
	static text_buf units;
	units.len = 0;
	for (int32_t i = 0; i < handles; i++) {
		append(&units, i == 0 ? "0:1" : " 0:1");
	}
	for (int32_t i = 0; i < stops; i++) {
		append_stop(t, i, units.bytes);
	}
}

static int test_a_tick_holds_up_to_its_command_limit(void)
{
	static ot_stream_store s;
	static text_buf t;
	int32_t line = UNTOUCHED_LINE;
	ot_stream_store_init(&s);
	build_tick_of_stops(&t, SIM_MAX_COMMANDS, 1);
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_OK);
	build_tick_of_stops(&t, SIM_MAX_COMMANDS + 1, 1);
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_ERR_SIM_STREAM_TICK_FULL);
	OT_EXPECT_EQ_I64(line, SPAWN_TICK_LINE + 1 + (SIM_MAX_COMMANDS * STOP_FIELDS));
	return 0;
}

static int test_a_command_holds_up_to_its_handle_limit(void)
{
	static ot_stream_store s;
	static text_buf t;
	int32_t line = UNTOUCHED_LINE;
	ot_stream_store_init(&s);
	build_tick_of_stops(&t, 1, SIM_COMMAND_MAX_ENTITIES);
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_OK);
	build_tick_of_stops(&t, 1, SIM_COMMAND_MAX_ENTITIES + 1);
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_ERR_SIM_COMMAND_ENTITY_COUNT);
	OT_EXPECT_EQ_I64(line, SPAWN_TICK_LINE + STOP_FIELDS);
	return 0;
}

static int test_the_writer_writes_a_read_stream_back_byte_for_byte(void)
{
	static ot_stream_store s;
	static text_buf t;
	static char written[TEXT_SIZE];
	ot_stream_store_init(&s);
	build(&t, 0, NULL, "");
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(&s, &t, &line), OT_OK);
	int32_t len = 0;
	OT_EXPECT_EQ_I64(sim_stream_write(&s.stream, &k_ot_stream_units, written, TEXT_SIZE, &len), OT_OK);
	OT_EXPECT_EQ_I64(len, t.len);
	OT_EXPECT(memcmp(written, t.bytes, (size_t)len) == 0);
	return 0;
}

static void edge_stream(sim_stream *stream, sim_command *commands)
{
	static sim_stream_tick ticks[] = { { 0, 0, 1 }, { UINT32_MAX, 1, 1 } };
	commands[0] = (sim_command){
		.player = SIM_MAX_PLAYERS - 1,
		.kind = SIM_CMD_SPAWN,
		.unit_type = 1,
		.target_x = OT_STREAM_MAP_WIDTH - 1,
		.target_y = OT_STREAM_MAP_HEIGHT - 1,
	};
	commands[1] = (sim_command){ .kind = SIM_CMD_MOVE, .entity_count = SIM_COMMAND_MAX_ENTITIES };
	for (uint32_t i = 0; i < SIM_COMMAND_MAX_ENTITIES; i++) {
		commands[1].entities[i] = sim_entity_make(LAST_INDEX - i, (uint16_t)(LAST_GENERATION - i));
	}
	*stream = (sim_stream){
		.header = {
			.game = OT_STR("0.2.0-dev"),
			.tables = sim_tables_hash(&k_ot_stream_terrain, &k_ot_stream_units),
			.map = OT_STR("a"),
			.seed = k_edge_seed,
			.player_count = SIM_MAX_PLAYERS,
			.cheats = false,
			.start = OT_STR("1970-01-01T00:00:00.000Z"),
		},
		.ticks = ticks,
		.tick_count = (int32_t)OT_TEST_COUNT(ticks),
		.commands = commands,
		.command_count = EDGE_COMMANDS,
	};
}

static int write_text(const sim_stream *stream, text_buf *out)
{
	OT_EXPECT_EQ_I64(sim_stream_write(stream, &k_ot_stream_units, out->bytes, TEXT_SIZE, &out->len), OT_OK);
	return 0;
}

/* Writes stream to first, reads first into s, and writes what it read to second. */
static int write_read_write(const sim_stream *stream, ot_stream_store *s, text_buf *first, text_buf *second)
{
	OT_EXPECT_EQ_I64(write_text(stream, first), 0);
	ot_stream_store_init(s);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(s, first, &line), OT_OK);
	return write_text(&s->stream, second);
}

static int test_a_written_stream_reads_back_the_same_and_writes_the_same_bytes(void)
{
	static ot_stream_store s;
	static sim_command commands[EDGE_COMMANDS];
	static text_buf first;
	static text_buf second;
	sim_stream edge;
	edge_stream(&edge, commands);
	OT_EXPECT_EQ_I64(write_read_write(&edge, &s, &first, &second), 0);
	OT_EXPECT(ot_same_stream(&s.stream, &edge));
	OT_EXPECT_EQ_I64(second.len, first.len);
	OT_EXPECT(memcmp(first.bytes, second.bytes, (size_t)first.len) == 0);
	return 0;
}

static int test_a_short_buffer_is_out_of_memory_and_gets_the_length_it_needs(void)
{
	static sim_command commands[EDGE_COMMANDS];
	static text_buf t;
	sim_stream edge;
	edge_stream(&edge, commands);
	int32_t needed = 0;
	OT_EXPECT_EQ_I64(sim_stream_write(&edge, &k_ot_stream_units, NULL, 0, &needed), OT_ERR_NO_MEMORY);
	int32_t len = 0;
	OT_EXPECT_EQ_I64(sim_stream_write(&edge, &k_ot_stream_units, t.bytes, needed - 1, &len), OT_ERR_NO_MEMORY);
	OT_EXPECT_EQ_I64(len, needed);
	OT_EXPECT_EQ_I64(sim_stream_write(&edge, &k_ot_stream_units, t.bytes, needed, &len), OT_OK);
	OT_EXPECT_EQ_I64(len, needed);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_a_header_reads_alone),
	OT_TEST_CASE(test_a_stream_reads_to_its_header_and_commands),
	OT_TEST_CASE(test_a_start_time_takes_each_field_at_its_bounds),
	OT_TEST_CASE(test_each_bad_header_names_its_error_and_line),
	OT_TEST_CASE(test_each_bad_tick_names_its_error_and_line),
	OT_TEST_CASE(test_an_empty_stream_has_no_header),
	OT_TEST_CASE(test_a_full_caller_array_fails_at_the_tick_or_command_that_misses_it),
	OT_TEST_CASE(test_a_tick_holds_up_to_its_command_limit),
	OT_TEST_CASE(test_a_command_holds_up_to_its_handle_limit),
	OT_TEST_CASE(test_the_writer_writes_a_read_stream_back_byte_for_byte),
	OT_TEST_CASE(test_a_written_stream_reads_back_the_same_and_writes_the_same_bytes),
	OT_TEST_CASE(test_a_short_buffer_is_out_of_memory_and_gets_the_length_it_needs),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
