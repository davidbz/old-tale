#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "spritetracer/tracer.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

static const char *const k_model_keys[] = { "version", "ground" };
static const char *const k_point_keys[] = { "kind", "at" };

static const char *const k_point_kinds[] = {
	[TRACER_POINT_MOUNT] = "mount",
	[TRACER_POINT_MUZZLE] = "muzzle",
	[TRACER_POINT_FIRE] = "fire",
	[TRACER_POINT_SMOKE] = "smoke",
};

enum {
	MODEL_VERSION = 1,
	WHOLE_FILE_LINE = 1,
	LARGEST_MODEL_SECTIONS = 1 + TRACER_MAX_POINTS,
	TABLE_SECTIONS = LARGEST_MODEL_SECTIONS + 1,
	TABLE_FIELDS = TABLE_SECTIONS * COUNT(k_point_keys),
};

typedef struct loader {
	const core_tbl *tbl;
	tracer_model *model;
	int32_t line;
	bool has_model_section;
} loader;

typedef ot_err (*section_loader)(loader *l, const core_tbl_section *section);

typedef struct section_schema {
	const char *kind;
	const char *const *keys;
	section_loader load;
	int32_t key_count;
	bool named;
} section_schema;

static double from_decimal(int64_t scaled)
{
	return (double)scaled / (double)CORE_TBL_DECIMAL_SCALE;
}

static const core_tbl_field *find_field(const loader *l, const core_tbl_section *section, const char *key)
{
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		if (core_str_eq(l->tbl->fields[i].key, key)) {
			return &l->tbl->fields[i];
		}
	}
	return NULL;
}

static OT_MUST_USE ot_err require(loader *l, const core_tbl_section *section, const char *key, core_str *value)
{
	const core_tbl_field *field = find_field(l, section, key);
	if (field == NULL) {
		l->line = section->line;
		return OT_ERR_MODEL_MISSING_KEY;
	}
	l->line = field->line;
	*value = field->value;
	return OT_OK;
}

static OT_MUST_USE ot_err read_decimals(
	loader *l, const core_tbl_section *section, const char *key, int64_t *out, int32_t count)
{
	core_str value;
	const ot_err err = require(l, section, key, &value);
	if (err != OT_OK) {
		return err;
	}
	return core_tbl_decimals(value, out, count);
}

static OT_MUST_USE ot_err read_choice(loader *l, const core_tbl_section *section, const char *key,
	const char *const *names, int32_t count, ot_err unknown, int32_t *out)
{
	core_str value;
	const ot_err err = require(l, section, key, &value);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t i = 0; i < count; i++) {
		if (core_str_eq(value, names[i])) {
			*out = i;
			return OT_OK;
		}
	}
	return unknown;
}

static OT_MUST_USE ot_err load_model(loader *l, const core_tbl_section *section)
{
	core_str value;
	ot_err err = require(l, section, "version", &value);
	if (err != OT_OK) {
		return err;
	}
	int64_t version = 0;
	err = core_tbl_int(value, &version);
	if (err != OT_OK) {
		return err;
	}
	if (version != MODEL_VERSION) {
		return OT_ERR_MODEL_VERSION;
	}
	int64_t ground = 0;
	err = read_decimals(l, section, "ground", &ground, 1);
	if (err != OT_OK) {
		return err;
	}
	l->model->ground = from_decimal(ground);
	l->has_model_section = true;
	return OT_OK;
}

static OT_MUST_USE ot_err load_point(loader *l, const core_tbl_section *section)
{
	tracer_model *model = l->model;
	if (model->point_count == TRACER_MAX_POINTS) {
		return OT_ERR_MODEL_FULL;
	}
	const int32_t i = model->point_count;
	int32_t kind = 0;
	ot_err err =
		read_choice(l, section, "kind", k_point_kinds, COUNT(k_point_kinds), OT_ERR_MODEL_UNKNOWN_POINT_KIND, &kind);
	if (err != OT_OK) {
		return err;
	}
	int64_t at[TRACER_AXES];
	err = read_decimals(l, section, "at", at, TRACER_AXES);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		model->point_at[i].xyz[axis] = from_decimal(at[axis]);
	}
	model->point_name[i] = section->name;
	model->point_kind[i] = (tracer_point_kind)kind;
	model->point_count++;
	return OT_OK;
}

static const section_schema k_schemas[] = {
	{ "model", k_model_keys, load_model, COUNT(k_model_keys), false },
	{ "point", k_point_keys, load_point, COUNT(k_point_keys), true },
};

static const section_schema *find_schema(core_str kind)
{
	for (int32_t i = 0; i < COUNT(k_schemas); i++) {
		if (core_str_eq(kind, k_schemas[i].kind)) {
			return &k_schemas[i];
		}
	}
	return NULL;
}

static bool is_key(const section_schema *schema, core_str key)
{
	for (int32_t i = 0; i < schema->key_count; i++) {
		if (core_str_eq(key, schema->keys[i])) {
			return true;
		}
	}
	return false;
}

static OT_MUST_USE ot_err check_keys(loader *l, const core_tbl_section *section, const section_schema *schema)
{
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		if (!is_key(schema, l->tbl->fields[i].key)) {
			l->line = l->tbl->fields[i].line;
			return OT_ERR_MODEL_UNKNOWN_KEY;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_section(loader *l, const core_tbl_section *section)
{
	l->line = section->line;
	const section_schema *schema = find_schema(section->kind);
	if (schema == NULL) {
		return OT_ERR_MODEL_UNKNOWN_SECTION;
	}
	if ((bool)(section->name.len > 0) != schema->named) {
		return OT_ERR_MODEL_SECTION_NAME;
	}
	const ot_err err = check_keys(l, section, schema);
	if (err != OT_OK) {
		return err;
	}
	return schema->load(l, section);
}

static OT_MUST_USE ot_err load_sections(loader *l)
{
	for (int32_t i = 0; i < l->tbl->section_count; i++) {
		const ot_err err = load_section(l, &l->tbl->sections[i]);
		if (err != OT_OK) {
			return err;
		}
	}
	l->line = WHOLE_FILE_LINE;
	if (!l->has_model_section) {
		return OT_ERR_MODEL_NO_MODEL_SECTION;
	}
	return OT_OK;
}

ot_err tracer_model_load(const char *text, int32_t len, tracer_model *out, int32_t *error_line)
{
	core_tbl_section sections[TABLE_SECTIONS];
	core_tbl_field fields[TABLE_FIELDS];
	core_tbl tbl = {
		.sections = sections,
		.section_capacity = TABLE_SECTIONS,
		.fields = fields,
		.field_capacity = TABLE_FIELDS,
	};
	ot_err err = core_tbl_parse(text, len, &tbl, error_line);
	if (err != OT_OK) {
		return err;
	}
	tracer_model model = { .point_count = 0 };
	loader l = { .tbl = &tbl, .model = &model, .line = WHOLE_FILE_LINE };
	err = load_sections(&l);
	if (err != OT_OK) {
		*error_line = l.line;
		return err;
	}
	*out = model;
	return OT_OK;
}
