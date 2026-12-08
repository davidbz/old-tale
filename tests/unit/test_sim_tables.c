#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "ot_test.h"
#include "sim/sim.h"

enum {
	TEXT_SIZE = 16384,
	PATH_SIZE = 512,
	HEADER_SIZE = 32,
	UNTOUCHED_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	SECTION_LINE = 1,
	FOOT_LINE = 2,
	WHEELED_LINE = 3,
	TRACKED_LINE = 4,
	AFTER_GRASS_LINE = 5,
	GRASS_FOOT = 4,
	GRASS_WHEELED = 5,
	GRASS_TRACKED = 6,
	GRASS = 0,
	WATER = 1,
	TWO_RECORDS = 2,
};

typedef struct text_buf {
	char bytes[TEXT_SIZE];
	int32_t len;
} text_buf;

typedef struct field_text {
	const char *key;
	const char *value;
} field_text;

typedef ot_err (*table_parser)(const text_buf *t, int32_t *line);

typedef struct table_kind {
	const char *kind;
	const field_text *fields;
	size_t field_count;
	table_parser parse;
	int32_t limit;
	const char *shipped;
} table_kind;

static ot_err parse_terrain(const text_buf *t, int32_t *line)
{
	sim_terrain terrain;
	return sim_terrain_parse(t->bytes, t->len, &terrain, line);
}

static const field_text k_grass[] = { { "foot", "4" }, { "wheeled", "5" }, { "tracked", "6" } };
static const table_kind k_terrain = {
	"terrain",
	k_grass,
	OT_TEST_COUNT(k_grass),
	parse_terrain,
	SIM_MAX_TERRAINS,
	"terrain.tbl",
};
static const char k_grass_header[] = "[terrain grass]";
static const char k_water[] = "[terrain water]\nfoot = 0\nwheeled = 0\ntracked = 0\n";

static const table_kind *const k_tables[] = { &k_terrain };
static const field_text k_no_change = { "", NULL };

static void append(text_buf *t, const char *piece)
{
	const size_t n = strlen(piece);
	assert((size_t)t->len + n < sizeof t->bytes);
	memcpy(t->bytes + t->len, piece, n);
	t->len += (int32_t)n;
}

static void append_field(text_buf *t, const char *key, const char *value)
{
	append(t, key);
	append(t, " = ");
	append(t, value);
	append(t, "\n");
}

/* The table's fields with change.key set to change.value: removed when the value is NULL, and added last when
 * the table has no such key. */
static void append_section(text_buf *t, const table_kind *table, const char *header, field_text change)
{
	append(t, header);
	append(t, "\n");
	bool found = false;
	for (size_t i = 0; i < table->field_count; i++) {
		const field_text *field = &table->fields[i];
		const bool changed = (bool)(strcmp(field->key, change.key) == 0);
		found = (bool)(found || changed);
		if (changed && change.value == NULL) {
			continue;
		}
		append_field(t, field->key, changed ? change.value : field->value);
	}
	if (!found && change.value != NULL) {
		append_field(t, change.key, change.value);
	}
}

static bool is_untouched(const void *object, size_t size)
{
	const uint8_t *bytes = object;
	for (size_t i = 0; i < size; i++) {
		if (bytes[i] != UNTOUCHED_BYTE) {
			return false;
		}
	}
	return true;
}

static bool is_grass_then_water(const sim_terrain *terrain)
{
	const int64_t grass[SIM_MOVEMENT_COUNT] = { GRASS_FOOT, GRASS_WHEELED, GRASS_TRACKED };
	bool costs = true;
	for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
		costs = (bool)(costs && terrain->cost[m][GRASS] == grass[m] && terrain->cost[m][WATER] == SIM_IMPASSABLE);
	}
	return (bool)(costs && terrain->count == TWO_RECORDS && core_str_eq(terrain->name[GRASS], "grass") &&
		core_str_eq(terrain->name[WATER], "water"));
}

static int test_terrain_keeps_file_order_and_a_cost_per_class(void)
{
	static text_buf t;
	append_section(&t, &k_terrain, k_grass_header, k_no_change);
	append(&t, k_water);
	sim_terrain terrain;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(sim_terrain_parse(t.bytes, t.len, &terrain, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	OT_EXPECT(is_grass_then_water(&terrain));
	return 0;
}

static int test_a_failed_terrain_parse_leaves_its_output_untouched(void)
{
	static text_buf t;
	append(&t, k_water);
	append_section(&t, &k_terrain, k_grass_header, (field_text){ "foot", "x" });
	sim_terrain terrain;
	memset(&terrain, UNTOUCHED_BYTE, sizeof terrain);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(sim_terrain_parse(t.bytes, t.len, &terrain, &line), OT_ERR_TBL_VALUE);
	OT_EXPECT(is_untouched(&terrain, sizeof terrain));
	return 0;
}

typedef struct bad_case {
	const table_kind *table;
	const char *header;
	field_text change;
	const char *after;
	ot_err err;
	int32_t line;
} bad_case;

static const bad_case k_bad[] = {
	{ &k_terrain, NULL, { "", NULL }, "", OT_ERR_SIM_TABLE_MISSING_SECTION, SECTION_LINE },
	{ &k_terrain, k_grass_header, { "", NULL }, "[unit tank]\n", OT_ERR_SIM_TABLE_UNKNOWN_SECTION, AFTER_GRASS_LINE },
	{ &k_terrain, "[terrain]", { "", NULL }, "", OT_ERR_SIM_TABLE_SECTION_NAME, SECTION_LINE },
	{ &k_terrain, k_grass_header, { "swim", "1" }, "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, AFTER_GRASS_LINE },
	{ &k_terrain, k_grass_header, { "tracked", NULL }, "", OT_ERR_SIM_TABLE_MISSING_KEY, SECTION_LINE },
	{ &k_terrain, k_grass_header, { "foot", "256" }, "", OT_ERR_SIM_TABLE_RANGE, FOOT_LINE },
	{ &k_terrain, k_grass_header, { "wheeled", "-1" }, "", OT_ERR_SIM_TABLE_RANGE, WHEELED_LINE },
	{ &k_terrain, k_grass_header, { "tracked", "1.5" }, "", OT_ERR_TBL_VALUE, TRACKED_LINE },
	{ &k_terrain, "[terrain grass", { "", NULL }, "", OT_ERR_TBL_SYNTAX, SECTION_LINE },
};

static int test_each_bad_table_names_its_error_and_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad); i++) {
		const bad_case *c = &k_bad[i];
		static text_buf t;
		t.len = 0;
		if (c->header != NULL) {
			append_section(&t, c->table, c->header, c->change);
		}
		append(&t, c->after);
		int32_t line = UNTOUCHED_LINE;
		const ot_err got = c->table->parse(&t, &line);
		if (got != c->err || line != c->line) {
			(void)fprintf(stderr, "case %zu: got %s at line %d, expected %s at line %d\n", i, ot_err_str(got), line,
				ot_err_str(c->err), c->line);
			return 1;
		}
	}
	return 0;
}

static void append_many(text_buf *t, const table_kind *table, int32_t count)
{
	t->len = 0;
	for (int32_t i = 0; i < count; i++) {
		char header[HEADER_SIZE];
		(void)snprintf(header, sizeof header, "[%s n%d]", table->kind, i);
		append_section(t, table, header, k_no_change);
	}
}

static int test_a_table_holds_up_to_its_limit(void)
{
	static text_buf t;
	for (size_t i = 0; i < OT_TEST_COUNT(k_tables); i++) {
		int32_t line = UNTOUCHED_LINE;
		append_many(&t, k_tables[i], k_tables[i]->limit);
		OT_EXPECT_EQ_I64(k_tables[i]->parse(&t, &line), OT_OK);
		append_many(&t, k_tables[i], k_tables[i]->limit + 1);
		OT_EXPECT_EQ_I64(k_tables[i]->parse(&t, &line), OT_ERR_TBL_FULL);
	}
	return 0;
}

static int load_shipped(const table_kind *table)
{
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/%s", OT_DATA_DIR, table->shipped);
	size_t size = 0;
	char *text = SDL_LoadFile(path, &size);
	OT_EXPECT(text != NULL);
	static text_buf t;
	t.len = 0;
	OT_EXPECT(size < sizeof t.bytes);
	memcpy(t.bytes, text, size);
	t.len = (int32_t)size;
	SDL_free(text);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(table->parse(&t, &line), OT_OK);
	return 0;
}

static int test_the_shipped_tables_load(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_tables); i++) {
		OT_EXPECT_EQ_I64(load_shipped(k_tables[i]), 0);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_terrain_keeps_file_order_and_a_cost_per_class),
	OT_TEST_CASE(test_a_failed_terrain_parse_leaves_its_output_untouched),
	OT_TEST_CASE(test_each_bad_table_names_its_error_and_line),
	OT_TEST_CASE(test_a_table_holds_up_to_its_limit),
	OT_TEST_CASE(test_the_shipped_tables_load),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
