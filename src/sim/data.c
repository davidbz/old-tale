#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/fx.h"
#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "sim/read.h"
#include "sim/sim.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

typedef enum map_key {
	MAP_VERSION,
	MAP_SIZE,
	MAP_KEYS,
} map_key;

typedef enum unit_key {
	UNIT_SPEED,
	UNIT_TURN_RATE,
	UNIT_MOVEMENT,
	UNIT_SHEET,
	UNIT_COST_SUPPLY,
	UNIT_COST_FUEL,
	UNIT_POP,
	UNIT_BUILD_TIME,
	UNIT_KEYS,
} unit_key;

typedef enum map_side {
	SIDE_WIDTH,
	SIDE_HEIGHT,
	SIDES,
} map_side;

enum {
	WHOLE_FILE_LINE = 1,
	NOT_FOUND = -1,
	MAX_KEYS = UNIT_KEYS,
	METERS_PER_TILE = 4,
	TICKS_PER_SECOND = 20,
	DEGREES_PER_TURN = 360,
	SPEED_OF_A_TILE_PER_TICK = METERS_PER_TILE * TICKS_PER_SECOND * CORE_TBL_DECIMAL_SCALE,
	TURN_RATE_OF_A_TURN_PER_TICK = DEGREES_PER_TURN * TICKS_PER_SECOND * CORE_TBL_DECIMAL_SCALE,
	TURN_RATE_OF_HALF_A_TURN_PER_TICK = TURN_RATE_OF_A_TURN_PER_TICK / 2,
	MAP_FORMAT_VERSION = 1,
	LETTERS = 'z' - 'a' + 1,
	MAP_SECTIONS = 1 + LETTERS + 1,
	MAP_FIELDS = MAP_KEYS + LETTERS + SIM_MAX_MAP_SIDE,
	DECIMAL_BASE = 10,
	SHORT_ROW_DIGITS = 2,
	LONG_ROW_DIGITS = 3,
	FIRST_LONG_ROW = 100,
};

static_assert(SIM_MAX_MAP_SIDE <= UINT16_MAX, "a map side fits in uint16_t");
static_assert(SIM_MAX_TERRAINS <= UINT8_MAX + 1, "a terrain index fits in a tile's uint8_t");
static_assert(SIM_MAX_UNIT_TYPES <= UINT8_MAX + 1, "a unit type fits in a command's uint8_t");
static_assert(
	(int32_t)CORE_ANGLE_FULL_TURN == (int32_t)CORE_FX_ONE, "a fraction of a turn in Q16.16 is a binary angle");

static const char *const k_movement_names[SIM_MOVEMENT_COUNT] = { "foot", "wheeled", "tracked" };
static const char *const k_map_keys[MAP_KEYS] = { "version", "size" };
static const char *const k_letter_keys[] = { "name" };
static const char *const k_unit_keys[UNIT_KEYS] = {
	"speed",
	"turn_rate",
	"movement",
	"sheet",
	"cost_supply",
	"cost_fuel",
	"pop",
	"build_time",
};

typedef struct economy_rule {
	unit_key key;
	int64_t min;
} economy_rule;

static const economy_rule k_economy_rules[] = {
	{ UNIT_COST_SUPPLY, 0 },
	{ UNIT_COST_FUEL, 0 },
	{ UNIT_POP, 1 },
	{ UNIT_BUILD_TIME, 1 },
};

typedef struct map_build {
	const sim_terrain *terrain;
	sim_map *map;
	const core_tbl_section *header;
	const core_tbl_section *rows;
	int32_t letter_terrain[LETTERS];
	bool declared[SIM_MAX_TERRAINS];
} map_build;

typedef struct reader {
	const core_tbl *tbl;
	int32_t line;
	sim_terrain *terrain;
	map_build *map;
	sim_units *units;
} reader;

typedef ot_err (*record_loader)(reader *r, const core_tbl_section *section, const core_tbl_field *const *fields);

/* With keys, every key is required and no other key is allowed. Without, the loader reads the fields. */
typedef struct section_schema {
	const char *kind;
	const char *const *keys;
	int32_t key_count;
	bool named;
	record_loader load;
} section_schema;

static const section_schema *find_schema(const section_schema *schemas, int32_t count, core_str kind)
{
	for (int32_t i = 0; i < count; i++) {
		if (core_str_eq(kind, schemas[i].kind)) {
			return &schemas[i];
		}
	}
	return NULL;
}

static int32_t index_of(core_str value, const char *const *names, int32_t count)
{
	for (int32_t i = 0; i < count; i++) {
		if (core_str_eq(value, names[i])) {
			return i;
		}
	}
	return NOT_FOUND;
}

static OT_MUST_USE ot_err read_fields(
	reader *r, const core_tbl_section *section, const section_schema *schema, const core_tbl_field **fields)
{
	assert(schema->key_count <= MAX_KEYS);
	for (int32_t k = 0; k < schema->key_count; k++) {
		fields[k] = NULL;
	}
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		const core_tbl_field *field = &r->tbl->fields[i];
		const int32_t k = index_of(field->key, schema->keys, schema->key_count);
		if (k == NOT_FOUND) {
			r->line = field->line;
			return OT_ERR_SIM_TABLE_UNKNOWN_KEY;
		}
		fields[k] = field;
	}
	for (int32_t k = 0; k < schema->key_count; k++) {
		if (fields[k] == NULL) {
			return OT_ERR_SIM_TABLE_MISSING_KEY;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_section(
	reader *r, const core_tbl_section *section, const section_schema *schemas, int32_t schema_count)
{
	r->line = section->line;
	const section_schema *schema = find_schema(schemas, schema_count, section->kind);
	if (schema == NULL) {
		return OT_ERR_SIM_TABLE_UNKNOWN_SECTION;
	}
	if ((bool)(section->name.len > 0) != schema->named) {
		return OT_ERR_SIM_TABLE_SECTION_NAME;
	}
	if (schema->keys == NULL) {
		return schema->load(r, section, NULL);
	}
	const core_tbl_field *fields[MAX_KEYS];
	const ot_err err = read_fields(r, section, schema, fields);
	if (err != OT_OK) {
		return err;
	}
	return schema->load(r, section, fields);
}

static OT_MUST_USE ot_err load_sections(reader *r, const section_schema *schemas, int32_t schema_count)
{
	r->line = WHOLE_FILE_LINE;
	if (r->tbl->section_count == 0) {
		return OT_ERR_SIM_TABLE_MISSING_SECTION;
	}
	for (int32_t i = 0; i < r->tbl->section_count; i++) {
		const ot_err err = load_section(r, &r->tbl->sections[i], schemas, schema_count);
		if (err != OT_OK) {
			return err;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err parse_sections(const char *text, int32_t len, core_tbl *tbl, reader *r,
	const section_schema *schemas, int32_t schema_count, int32_t *error_line)
{
	ot_err err = core_tbl_parse(text, len, tbl, error_line);
	if (err != OT_OK) {
		return err;
	}
	r->tbl = tbl;
	err = load_sections(r, schemas, schema_count);
	if (err != OT_OK) {
		*error_line = r->line;
	}
	return err;
}

ot_err sim_read_int(core_str value, int64_t min, int64_t max, int64_t *out)
{
	int64_t parsed = 0;
	const ot_err err = core_tbl_int(value, &parsed);
	if (err != OT_OK) {
		return err;
	}
	if (parsed < min || parsed > max) {
		return OT_ERR_SIM_TABLE_RANGE;
	}
	*out = parsed;
	return OT_OK;
}

static OT_MUST_USE ot_err read_int(reader *r, const core_tbl_field *field, int64_t min, int64_t max, int64_t *out)
{
	r->line = field->line;
	return sim_read_int(field->value, min, max, out);
}

static OT_MUST_USE ot_err load_terrain(reader *r, const core_tbl_section *section, const core_tbl_field *const *fields)
{
	sim_terrain *terrain = r->terrain;
	assert(terrain->count < SIM_MAX_TERRAINS);
	for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
		int64_t cost = 0;
		const ot_err err = read_int(r, fields[m], SIM_IMPASSABLE, UINT8_MAX, &cost);
		if (err != OT_OK) {
			return err;
		}
		terrain->cost[m][terrain->count] = (uint8_t)cost;
	}
	terrain->name[terrain->count] = section->name;
	terrain->count++;
	return OT_OK;
}

static OT_MUST_USE ot_err read_per_tick(
	reader *r, const core_tbl_field *field, core_fx one_per_tick, core_fx max, core_fx *out)
{
	r->line = field->line;
	int64_t value = 0;
	const ot_err err = core_tbl_decimal(field->value, &value);
	if (err != OT_OK) {
		return err;
	}
	if (value <= 0 || value > max) {
		return OT_ERR_SIM_TABLE_RANGE;
	}
	const core_fx per_tick = core_fx_div((core_fx)value, one_per_tick);
	if (per_tick == 0) {
		return OT_ERR_SIM_TABLE_RANGE;
	}
	*out = per_tick;
	return OT_OK;
}

static OT_MUST_USE ot_err read_unit_type(reader *r, const core_tbl_field *const *fields, sim_unit_type *out)
{
	core_fx tiles = 0;
	core_fx turn = 0;
	ot_err err = read_per_tick(r, fields[UNIT_SPEED], SPEED_OF_A_TILE_PER_TICK, SPEED_OF_A_TILE_PER_TICK, &tiles);
	if (err != OT_OK) {
		return err;
	}
	err = read_per_tick(
		r, fields[UNIT_TURN_RATE], TURN_RATE_OF_A_TURN_PER_TICK, TURN_RATE_OF_HALF_A_TURN_PER_TICK, &turn);
	if (err != OT_OK) {
		return err;
	}
	r->line = fields[UNIT_MOVEMENT]->line;
	const int32_t movement = index_of(fields[UNIT_MOVEMENT]->value, k_movement_names, SIM_MOVEMENT_COUNT);
	if (movement == NOT_FOUND) {
		return OT_ERR_SIM_UNIT_MOVEMENT;
	}
	*out = (sim_unit_type){ .tiles_per_tick = tiles, .turn_per_tick = (core_angle)turn, .movement = (uint8_t)movement };
	return OT_OK;
}

static OT_MUST_USE ot_err check_economy(reader *r, const core_tbl_field *const *fields)
{
	for (int32_t i = 0; i < COUNT(k_economy_rules); i++) {
		int64_t value = 0;
		const economy_rule *rule = &k_economy_rules[i];
		const ot_err err = read_int(r, fields[rule->key], rule->min, INT32_MAX, &value);
		if (err != OT_OK) {
			return err;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_unit(reader *r, const core_tbl_section *section, const core_tbl_field *const *fields)
{
	sim_units *units = r->units;
	assert(units->count < SIM_MAX_UNIT_TYPES);
	ot_err err = read_unit_type(r, fields, &units->type[units->count]);
	if (err != OT_OK) {
		return err;
	}
	r->line = fields[UNIT_SHEET]->line;
	err = core_tbl_check_name(fields[UNIT_SHEET]->value);
	if (err != OT_OK) {
		return err;
	}
	err = check_economy(r, fields);
	if (err != OT_OK) {
		return err;
	}
	units->name[units->count] = section->name;
	units->sheet[units->count] = fields[UNIT_SHEET]->value;
	units->count++;
	return OT_OK;
}

static OT_MUST_USE ot_err load_map_header(
	reader *r, const core_tbl_section *section, const core_tbl_field *const *fields)
{
	r->line = fields[MAP_VERSION]->line;
	int64_t version = 0;
	ot_err err = core_tbl_int(fields[MAP_VERSION]->value, &version);
	if (err != OT_OK) {
		return err;
	}
	if (version != MAP_FORMAT_VERSION) {
		return OT_ERR_SIM_MAP_VERSION;
	}
	r->line = fields[MAP_SIZE]->line;
	int64_t size[SIDES];
	err = core_tbl_ints(fields[MAP_SIZE]->value, size, SIDES);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t side = 0; side < SIDES; side++) {
		if (size[side] < 1 || size[side] > SIM_MAX_MAP_SIDE) {
			return OT_ERR_SIM_MAP_SIZE;
		}
	}
	r->map->map->width = (uint16_t)size[SIDE_WIDTH];
	r->map->map->height = (uint16_t)size[SIDE_HEIGHT];
	r->map->header = section;
	return OT_OK;
}

static bool is_letter(char c)
{
	return (bool)(c >= 'a' && c <= 'z');
}

static int32_t terrain_named(const sim_terrain *terrain, core_str name)
{
	for (uint32_t t = 0; t < terrain->count; t++) {
		if (core_str_same(name, terrain->name[t])) {
			return (int32_t)t;
		}
	}
	return NOT_FOUND;
}

static OT_MUST_USE ot_err load_letter(reader *r, const core_tbl_section *section, const core_tbl_field *const *fields)
{
	map_build *build = r->map;
	if (section->name.len != 1 || !is_letter(section->name.ptr[0])) {
		return OT_ERR_SIM_MAP_LETTER;
	}
	r->line = fields[0]->line;
	const int32_t terrain = terrain_named(build->terrain, fields[0]->value);
	if (terrain == NOT_FOUND) {
		return OT_ERR_SIM_MAP_UNKNOWN_TERRAIN;
	}
	if (build->declared[terrain]) {
		return OT_ERR_SIM_MAP_TERRAIN_TWICE;
	}
	build->declared[terrain] = true;
	build->letter_terrain[section->name.ptr[0] - 'a'] = terrain;
	return OT_OK;
}

static OT_MUST_USE ot_err note_rows(reader *r, const core_tbl_section *section, const core_tbl_field *const *fields)
{
	(void)fields;
	r->map->rows = section;
	return OT_OK;
}

static bool is_row_key(core_str key, int32_t row)
{
	const int32_t digits = row < FIRST_LONG_ROW ? SHORT_ROW_DIGITS : LONG_ROW_DIGITS;
	if (key.len != 1 + digits || key.ptr[0] != 'r') {
		return false;
	}
	int32_t rest = row;
	for (int32_t i = digits; i >= 1; i--) {
		if (key.ptr[i] != (char)('0' + (rest % DECIMAL_BASE))) {
			return false;
		}
		rest /= DECIMAL_BASE;
	}
	return true;
}

static int32_t terrain_of_letter(const map_build *build, char letter)
{
	if (!is_letter(letter)) {
		return NOT_FOUND;
	}
	return build->letter_terrain[letter - 'a'];
}

static OT_MUST_USE ot_err read_row(reader *r, const core_tbl_field *row, int32_t y)
{
	sim_map *map = r->map->map;
	r->line = row->line;
	if (!is_row_key(row->key, y)) {
		return OT_ERR_SIM_MAP_ROW_KEY;
	}
	if (row->value.len != map->width) {
		return OT_ERR_SIM_MAP_ROW_LENGTH;
	}
	for (int32_t x = 0; x < map->width; x++) {
		const int32_t terrain = terrain_of_letter(r->map, row->value.ptr[x]);
		if (terrain == NOT_FOUND) {
			return OT_ERR_SIM_MAP_UNDECLARED_LETTER;
		}
		map->terrain[(y * map->width) + x] = (uint8_t)terrain;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_rows(reader *r)
{
	const map_build *build = r->map;
	r->line = WHOLE_FILE_LINE;
	if (build->header == NULL || build->rows == NULL) {
		return OT_ERR_SIM_TABLE_MISSING_SECTION;
	}
	r->line = build->rows->line;
	if (build->rows->field_count != build->map->height) {
		return OT_ERR_SIM_MAP_ROW_COUNT;
	}
	for (int32_t y = 0; y < build->map->height; y++) {
		const ot_err err = read_row(r, &r->tbl->fields[build->rows->first_field + y], y);
		if (err != OT_OK) {
			return err;
		}
	}
	return OT_OK;
}

static const section_schema k_terrain_schema = { "terrain", k_movement_names, SIM_MOVEMENT_COUNT, true, load_terrain };
static const section_schema k_unit_schema = { "unit", k_unit_keys, UNIT_KEYS, true, load_unit };
static const section_schema k_map_schemas[] = {
	{ "map", k_map_keys, MAP_KEYS, false, load_map_header },
	{ "terrain", k_letter_keys, COUNT(k_letter_keys), true, load_letter },
	{ "rows", NULL, 0, false, note_rows },
};

ot_err sim_terrain_parse(const char *text, int32_t len, sim_terrain *out, int32_t *error_line)
{
	core_tbl_section sections[SIM_MAX_TERRAINS];
	core_tbl_field fields[SIM_MAX_TERRAINS * SIM_MOVEMENT_COUNT];
	core_tbl tbl = {
		.sections = sections,
		.section_capacity = COUNT(sections),
		.fields = fields,
		.field_capacity = COUNT(fields),
	};
	sim_terrain terrain = { 0 };
	reader r = { .terrain = &terrain };
	const ot_err err = parse_sections(text, len, &tbl, &r, &k_terrain_schema, 1, error_line);
	if (err != OT_OK) {
		return err;
	}
	*out = terrain;
	return OT_OK;
}

ot_err sim_units_parse(const char *text, int32_t len, sim_units *out, int32_t *error_line)
{
	core_tbl_section sections[SIM_MAX_UNIT_TYPES];
	core_tbl_field fields[SIM_MAX_UNIT_TYPES * UNIT_KEYS];
	core_tbl tbl = {
		.sections = sections,
		.section_capacity = COUNT(sections),
		.fields = fields,
		.field_capacity = COUNT(fields),
	};
	sim_units units = { 0 };
	reader r = { .units = &units };
	const ot_err err = parse_sections(text, len, &tbl, &r, &k_unit_schema, 1, error_line);
	if (err != OT_OK) {
		return err;
	}
	*out = units;
	return OT_OK;
}

static OT_MUST_USE ot_err read_map(const char *text, int32_t len, map_build *build, int32_t *error_line)
{
	core_tbl_section sections[MAP_SECTIONS];
	core_tbl_field fields[MAP_FIELDS];
	core_tbl tbl = {
		.sections = sections,
		.section_capacity = COUNT(sections),
		.fields = fields,
		.field_capacity = COUNT(fields),
	};
	reader r = { .map = build };
	ot_err err = parse_sections(text, len, &tbl, &r, k_map_schemas, COUNT(k_map_schemas), error_line);
	if (err != OT_OK) {
		return err;
	}
	err = read_rows(&r);
	if (err != OT_OK) {
		*error_line = r.line;
	}
	return err;
}

ot_err sim_map_parse(const char *text, int32_t len, const sim_terrain *terrain, sim_map *out, int32_t *error_line)
{
	sim_map map = { 0 };
	map_build build = { .terrain = terrain, .map = &map };
	for (int32_t i = 0; i < LETTERS; i++) {
		build.letter_terrain[i] = NOT_FOUND;
	}
	const ot_err err = read_map(text, len, &build, error_line);
	if (err != OT_OK) {
		return err;
	}
	*out = map;
	return OT_OK;
}
