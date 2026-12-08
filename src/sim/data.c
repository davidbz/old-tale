#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "sim/sim.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

enum {
	WHOLE_FILE_LINE = 1,
	NOT_FOUND = -1,
	MAX_KEYS = SIM_MOVEMENT_COUNT,
};

static const char *const k_movement_names[SIM_MOVEMENT_COUNT] = { "foot", "wheeled", "tracked" };

typedef struct reader {
	const core_tbl *tbl;
	int32_t line;
	sim_terrain *terrain;
} reader;

typedef ot_err (*record_loader)(reader *r, const core_tbl_section *section, const core_tbl_field *const *fields);

/* Every key is required, and no other key is allowed. */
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

static OT_MUST_USE ot_err read_int(reader *r, const core_tbl_field *field, int64_t min, int64_t max, int64_t *out)
{
	r->line = field->line;
	int64_t value = 0;
	const ot_err err = core_tbl_int(field->value, &value);
	if (err != OT_OK) {
		return err;
	}
	if (value < min || value > max) {
		return OT_ERR_SIM_TABLE_RANGE;
	}
	*out = value;
	return OT_OK;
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

static const section_schema k_terrain_schema = { "terrain", k_movement_names, SIM_MOVEMENT_COUNT, true, load_terrain };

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
