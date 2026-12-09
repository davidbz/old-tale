#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/fx.h"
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
	SPEED_LINE = 2,
	TURN_RATE_LINE = 3,
	MOVEMENT_LINE = 4,
	SHEET_LINE = 5,
	SUPPLY_LINE = 6,
	FUEL_LINE = 7,
	POP_LINE = 8,
	BUILD_TIME_LINE = 9,
	AFTER_TANK_LINE = 10,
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

static ot_err parse_units(const text_buf *t, int32_t *line)
{
	sim_units units;
	return sim_units_parse(t->bytes, t->len, &units, line);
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

static const field_text k_tank[] = {
	{ "speed", "6" },
	{ "turn_rate", "45" },
	{ "movement", "tracked" },
	{ "sheet", "tank_item" },
	{ "cost_supply", "320" },
	{ "cost_fuel", "50" },
	{ "pop", "6" },
	{ "build_time", "35" },
};
static const table_kind k_units = {
	"unit",
	k_tank,
	OT_TEST_COUNT(k_tank),
	parse_units,
	SIM_MAX_UNIT_TYPES,
	"units.tbl",
};
static const char k_tank_header[] = "[unit light_tank]";

static const table_kind *const k_tables[] = { &k_terrain, &k_units };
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

typedef struct rate_case {
	field_text change;
	int64_t tiles_per_tick;
	int64_t turn_per_tick;
} rate_case;

/* A tile is 4 m and a tick 1/20 s, so v m/s is v × 65536 / 80 in Q16.16 tiles per tick, and d degrees per second
 * is d × 65536 / 7200 binary angle per tick. */
static const rate_case k_rates[] = {
	{ { "speed", "6" }, 4915, 410 },
	{ { "speed", "6.5" }, 5325, 410 },
	{ { "speed", "0.0007" }, 1, 410 },
	{ { "speed", "80" }, CORE_FX_ONE, 410 },
	{ { "turn_rate", "30" }, 4915, 273 },
	{ { "turn_rate", "3600" }, 4915, CORE_ANGLE_HALF_TURN },
};

static ot_err parse_tank(field_text change, sim_unit_type *out)
{
	static text_buf t;
	t.len = 0;
	append_section(&t, &k_units, k_tank_header, change);
	sim_units units;
	int32_t line = UNTOUCHED_LINE;
	const ot_err err = sim_units_parse(t.bytes, t.len, &units, &line);
	if (err != OT_OK) {
		return err;
	}
	*out = units.type[0];
	return OT_OK;
}

static int test_rates_convert_to_per_tick_values_rounded_to_nearest(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_rates); i++) {
		const rate_case *c = &k_rates[i];
		sim_unit_type type = { 0 };
		const ot_err err = parse_tank(c->change, &type);
		if (err != OT_OK || type.tiles_per_tick != c->tiles_per_tick || type.turn_per_tick != c->turn_per_tick) {
			(void)fprintf(stderr, "%s = %s: got %s, %d and %d\n", c->change.key, c->change.value, ot_err_str(err),
				type.tiles_per_tick, type.turn_per_tick);
			return 1;
		}
	}
	return 0;
}

static bool is_tank_then_truck(const sim_units *units)
{
	return (bool)(units->count == TWO_RECORDS && core_str_eq(units->name[0], "light_tank") &&
		core_str_eq(units->name[1], "truck") && core_str_eq(units->sheet[0], "tank_item") &&
		units->type[0].movement == SIM_MOVEMENT_TRACKED && units->type[1].movement == SIM_MOVEMENT_WHEELED);
}

static int test_a_unit_keeps_its_name_sheet_and_movement(void)
{
	static text_buf t;
	append_section(&t, &k_units, k_tank_header, k_no_change);
	append_section(&t, &k_units, "[unit truck]", (field_text){ "movement", "wheeled" });
	sim_units units;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(sim_units_parse(t.bytes, t.len, &units, &line), OT_OK);
	OT_EXPECT(is_tank_then_truck(&units));
	return 0;
}

static int test_a_failed_unit_parse_leaves_its_output_untouched(void)
{
	static text_buf t;
	append_section(&t, &k_units, k_tank_header, k_no_change);
	append_section(&t, &k_units, "[unit truck]", (field_text){ "pop", "0" });
	sim_units units;
	memset(&units, UNTOUCHED_BYTE, sizeof units);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(sim_units_parse(t.bytes, t.len, &units, &line), OT_ERR_SIM_TABLE_RANGE);
	OT_EXPECT(is_untouched(&units, sizeof units));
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
	{ &k_units, NULL, { "", NULL }, "", OT_ERR_SIM_TABLE_MISSING_SECTION, SECTION_LINE },
	{ &k_units, k_tank_header, { "", NULL }, "[terrain grass]\n", OT_ERR_SIM_TABLE_UNKNOWN_SECTION, AFTER_TANK_LINE },
	{ &k_units, "[unit]", { "", NULL }, "", OT_ERR_SIM_TABLE_SECTION_NAME, SECTION_LINE },
	{ &k_units, k_tank_header, { "armor", "5" }, "", OT_ERR_SIM_TABLE_UNKNOWN_KEY, AFTER_TANK_LINE },
	{ &k_units, k_tank_header, { "build_time", NULL }, "", OT_ERR_SIM_TABLE_MISSING_KEY, SECTION_LINE },
	{ &k_units, k_tank_header, { "speed", "0" }, "", OT_ERR_SIM_TABLE_RANGE, SPEED_LINE },
	{ &k_units, k_tank_header, { "speed", "-6" }, "", OT_ERR_SIM_TABLE_RANGE, SPEED_LINE },
	{ &k_units, k_tank_header, { "speed", "0.0006" }, "", OT_ERR_SIM_TABLE_RANGE, SPEED_LINE },
	{ &k_units, k_tank_header, { "speed", "80.0001" }, "", OT_ERR_SIM_TABLE_RANGE, SPEED_LINE },
	{ &k_units, k_tank_header, { "speed", "fast" }, "", OT_ERR_TBL_VALUE, SPEED_LINE },
	{ &k_units, k_tank_header, { "turn_rate", "0.0001" }, "", OT_ERR_SIM_TABLE_RANGE, TURN_RATE_LINE },
	{ &k_units, k_tank_header, { "turn_rate", "3600.0001" }, "", OT_ERR_SIM_TABLE_RANGE, TURN_RATE_LINE },
	{ &k_units, k_tank_header, { "movement", "hover" }, "", OT_ERR_SIM_UNIT_MOVEMENT, MOVEMENT_LINE },
	{ &k_units, k_tank_header, { "sheet", "Light_Tank" }, "", OT_ERR_TBL_VALUE, SHEET_LINE },
	{ &k_units, k_tank_header, { "cost_supply", "-1" }, "", OT_ERR_SIM_TABLE_RANGE, SUPPLY_LINE },
	{ &k_units, k_tank_header, { "cost_fuel", "-1" }, "", OT_ERR_SIM_TABLE_RANGE, FUEL_LINE },
	{ &k_units, k_tank_header, { "cost_fuel", "2147483648" }, "", OT_ERR_SIM_TABLE_RANGE, FUEL_LINE },
	{ &k_units, k_tank_header, { "pop", "0" }, "", OT_ERR_SIM_TABLE_RANGE, POP_LINE },
	{ &k_units, k_tank_header, { "build_time", "0" }, "", OT_ERR_SIM_TABLE_RANGE, BUILD_TIME_LINE },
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

typedef struct table_texts {
	text_buf terrain;
	text_buf units;
} table_texts;

typedef struct hash_case {
	const char *grass_header;
	field_text grass_change;
	field_text tank_change;
	bool same;
} hash_case;

static const hash_case k_hash_cases[] = {
	{ k_grass_header, { "foot", "5" }, { "", NULL }, false },
	{ "[terrain meadow]", { "", NULL }, { "", NULL }, false },
	{ k_grass_header, { "", NULL }, { "speed", "7" }, false },
	{ k_grass_header, { "", NULL }, { "turn_rate", "50" }, false },
	{ k_grass_header, { "", NULL }, { "movement", "foot" }, false },
	{ k_grass_header, { "", NULL }, { "speed", "6.0" }, true },
	{ k_grass_header, { "", NULL }, { "sheet", "other_item" }, true },
	{ k_grass_header, { "", NULL }, { "cost_supply", "1" }, true },
};

static void build_texts(table_texts *t, const hash_case *c)
{
	t->terrain.len = 0;
	t->units.len = 0;
	append_section(&t->terrain, &k_terrain, c->grass_header, c->grass_change);
	append(&t->terrain, k_water);
	append_section(&t->units, &k_units, k_tank_header, c->tank_change);
}

static int hash_texts(const table_texts *t, uint64_t *out)
{
	sim_terrain terrain;
	sim_units units;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(sim_terrain_parse(t->terrain.bytes, t->terrain.len, &terrain, &line), OT_OK);
	OT_EXPECT_EQ_I64(sim_units_parse(t->units.bytes, t->units.len, &units, &line), OT_OK);
	*out = sim_tables_hash(&terrain, &units);
	return 0;
}

static const hash_case k_unchanged = { k_grass_header, { "", NULL }, { "", NULL }, true };

static int test_the_table_hash_follows_what_the_sim_reads(void)
{
	static table_texts t;
	uint64_t base = 0;
	build_texts(&t, &k_unchanged);
	OT_EXPECT_EQ_I64(hash_texts(&t, &base), 0);
	for (size_t i = 0; i < OT_TEST_COUNT(k_hash_cases); i++) {
		uint64_t changed = 0;
		build_texts(&t, &k_hash_cases[i]);
		OT_EXPECT_EQ_I64(hash_texts(&t, &changed), 0);
		if ((bool)(changed == base) != k_hash_cases[i].same) {
			(void)fprintf(stderr, "case %zu: the hash %s\n", i, k_hash_cases[i].same ? "changed" : "stayed");
			return 1;
		}
	}
	return 0;
}

static int test_the_table_hash_ignores_field_order_and_blank_lines(void)
{
	static table_texts t;
	uint64_t base = 0;
	build_texts(&t, &k_unchanged);
	OT_EXPECT_EQ_I64(hash_texts(&t, &base), 0);
	t.terrain.len = 0;
	append(&t.terrain, "\n[terrain grass]\ntracked = 6\nfoot = 4\nwheeled = 5\n\n\n");
	append(&t.terrain, k_water);
	uint64_t reordered = 0;
	OT_EXPECT_EQ_I64(hash_texts(&t, &reordered), 0);
	OT_EXPECT(reordered == base);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_terrain_keeps_file_order_and_a_cost_per_class),
	OT_TEST_CASE(test_a_failed_terrain_parse_leaves_its_output_untouched),
	OT_TEST_CASE(test_rates_convert_to_per_tick_values_rounded_to_nearest),
	OT_TEST_CASE(test_a_unit_keeps_its_name_sheet_and_movement),
	OT_TEST_CASE(test_a_failed_unit_parse_leaves_its_output_untouched),
	OT_TEST_CASE(test_each_bad_table_names_its_error_and_line),
	OT_TEST_CASE(test_a_table_holds_up_to_its_limit),
	OT_TEST_CASE(test_the_shipped_tables_load),
	OT_TEST_CASE(test_the_table_hash_follows_what_the_sim_reads),
	OT_TEST_CASE(test_the_table_hash_ignores_field_order_and_blank_lines),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
