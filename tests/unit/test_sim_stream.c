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
	UNTOUCHED_LINE = -7,
	BASE_PLAYERS = 2,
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
	MOVE_KIND_LINE = 23,
	DESTROY_TICK_LINE = 30,
};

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

static const uint64_t k_base_tables = 0x1ef4f2618dcff100ULL;
static const uint64_t k_base_seed = 0x2aU;

static bool is_base_header(const sim_stream_header *h)
{
	return (bool)(core_str_eq(h->game, "0.1.0") && core_str_eq(h->map, "field") &&
		core_str_eq(h->start, "2026-12-09T10:00:00.000Z") && h->tables == k_base_tables && h->seed == k_base_seed &&
		h->player_count == BASE_PLAYERS && h->cheats);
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

static int test_each_bad_header_names_its_error_and_line(void)
{
	static ot_stream_store s;
	static text_buf t;
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_headers); i++) {
		const bad_case *c = &k_bad_headers[i];
		ot_stream_store_init(&s);
		build(&t, c->changed_line, c->replacement, c->after);
		OT_EXPECT_EQ_I64(expect_header_fails(&s, &t, c, i), 0);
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
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_a_header_reads_alone),
	OT_TEST_CASE(test_a_start_time_takes_each_field_at_its_bounds),
	OT_TEST_CASE(test_each_bad_header_names_its_error_and_line),
	OT_TEST_CASE(test_an_empty_stream_has_no_header),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
