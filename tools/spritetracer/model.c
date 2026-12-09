#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "spritetracer/tracer.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

static const char *const k_model_keys[] = { "version", "ground", "directions", "outline", "light_scale" };
static const char *const k_material_keys[] = {
	"ramp",
	"pattern",
	"pattern_ramp",
	"seed",
	"mud",
	"dust",
	"rust",
	"scorch",
	"soot",
	"shade",
};
static const char *const k_part_keys[] = { "shape", "size", "transform", "material" };
static const char *const k_point_keys[] = { "kind", "at" };

static const char *const k_shapes[] = {
	[TRACER_SHAPE_BOX] = "box",
	[TRACER_SHAPE_CYLINDER] = "cylinder",
	[TRACER_SHAPE_ELLIPSOID] = "ellipsoid",
	[TRACER_SHAPE_WEDGE] = "wedge",
};
static const char *const k_patterns[] = {
	[TRACER_PATTERN_SOLID] = "solid",
	[TRACER_PATTERN_CAMO] = "camo",
};
static const char *const k_weathering[] = {
	[TRACER_WEATHERING_MUD] = "mud",
	[TRACER_WEATHERING_DUST] = "dust",
	[TRACER_WEATHERING_RUST] = "rust",
	[TRACER_WEATHERING_SCORCH] = "scorch",
	[TRACER_WEATHERING_SOOT] = "soot",
};

const char *const k_tracer_point_kinds[] = {
	[TRACER_POINT_MOUNT] = "mount",
	[TRACER_POINT_MUZZLE] = "muzzle",
	[TRACER_POINT_FIRE] = "fire",
	[TRACER_POINT_SMOKE] = "smoke",
};

const char k_tracer_fire_ramp[] = "fire";
static const double k_half = 0.5;

enum {
	MODEL_VERSION = 1,
	OUTLINE_ON = 1,
	SEED_MAX = INT32_MAX,
	AMOUNT_MAX = CORE_TBL_DECIMAL_SCALE,
	ROTATION_ENTRY_MAX = CORE_TBL_DECIMAL_SCALE,
	TRANSFORM_VALUES = TRACER_AXES * TRACER_AFFINE_COLUMNS,
	WHOLE_FILE_LINE = 1,
	LARGEST_MODEL_SECTIONS = 1 + TRACER_MAX_PARTS + TRACER_MAX_MATERIALS + TRACER_MAX_POINTS,
	TABLE_SECTIONS = LARGEST_MODEL_SECTIONS + 1,
	TABLE_FIELDS = TABLE_SECTIONS * COUNT(k_material_keys),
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

static OT_MUST_USE ot_err forbid(loader *l, const core_tbl_section *section, const char *key)
{
	const core_tbl_field *field = find_field(l, section, key);
	if (field != NULL) {
		l->line = field->line;
		return OT_ERR_MODEL_KEY_NOT_ALLOWED;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_name(loader *l, const core_tbl_section *section, const char *key, core_str *out)
{
	core_str value;
	ot_err err = require(l, section, key, &value);
	if (err != OT_OK) {
		return err;
	}
	err = core_tbl_check_name(value);
	if (err != OT_OK) {
		return err;
	}
	*out = value;
	return OT_OK;
}

static OT_MUST_USE ot_err read_bounded_int(
	loader *l, const core_tbl_section *section, const char *key, int64_t max, int64_t *out)
{
	core_str value;
	ot_err err = require(l, section, key, &value);
	if (err != OT_OK) {
		return err;
	}
	int64_t number = 0;
	err = core_tbl_int(value, &number);
	if (err != OT_OK) {
		return err;
	}
	if (number < 0 || number > max) {
		return OT_ERR_MODEL_RANGE;
	}
	*out = number;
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

static OT_MUST_USE ot_err read_amount(loader *l, const core_tbl_section *section, const char *key, double *out)
{
	int64_t amount = 0;
	const ot_err err = read_decimals(l, section, key, &amount, 1);
	if (err != OT_OK) {
		return err;
	}
	if (amount < 0 || amount > AMOUNT_MAX) {
		return OT_ERR_MODEL_RANGE;
	}
	*out = from_decimal(amount);
	return OT_OK;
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

static bool has_key(const loader *l, const core_tbl_section *section, const char *key)
{
	return (bool)(find_field(l, section, key) != NULL);
}

static OT_MUST_USE ot_err load_directions(loader *l, const core_tbl_section *section)
{
	int64_t directions = 0;
	const ot_err err = read_bounded_int(l, section, "directions", TRACER_DIRECTIONS, &directions);
	if (err != OT_OK) {
		return err;
	}
	if (directions != 1 && directions != TRACER_DIRECTIONS) {
		return OT_ERR_MODEL_RANGE;
	}
	l->model->directions = (int32_t)directions;
	return OT_OK;
}

static OT_MUST_USE ot_err load_outline(loader *l, const core_tbl_section *section)
{
	int64_t outline = 0;
	const ot_err err = read_bounded_int(l, section, "outline", OUTLINE_ON, &outline);
	if (err != OT_OK) {
		return err;
	}
	l->model->outline = (bool)(outline == OUTLINE_ON);
	return OT_OK;
}

static OT_MUST_USE ot_err load_look(loader *l, const core_tbl_section *section)
{
	ot_err err = has_key(l, section, "directions") ? load_directions(l, section) : OT_OK;
	if (err != OT_OK) {
		return err;
	}
	err = has_key(l, section, "outline") ? load_outline(l, section) : OT_OK;
	if (err != OT_OK) {
		return err;
	}
	return has_key(l, section, "light_scale") ? read_amount(l, section, "light_scale", &l->model->light_scale) : OT_OK;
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
	err = load_look(l, section);
	if (err != OT_OK) {
		return err;
	}
	l->has_model_section = true;
	return OT_OK;
}

static OT_MUST_USE ot_err load_pattern_ramp(loader *l, const core_tbl_section *section, int32_t material)
{
	if (l->model->material_pattern[material] == TRACER_PATTERN_SOLID) {
		return forbid(l, section, "pattern_ramp");
	}
	core_str ramp;
	const ot_err err = read_name(l, section, "pattern_ramp", &ramp);
	if (err != OT_OK) {
		return err;
	}
	if (core_str_eq(ramp, k_tracer_fire_ramp)) {
		return OT_ERR_MODEL_FIRE_CAMO;
	}
	l->model->material_pattern_ramp[material] = ramp;
	return OT_OK;
}

static OT_MUST_USE ot_err load_glow(loader *l, const core_tbl_section *section, int32_t material)
{
	for (int32_t w = 0; w < TRACER_WEATHERING_COUNT; w++) {
		const ot_err err = forbid(l, section, k_weathering[w]);
		if (err != OT_OK) {
			return err;
		}
	}
	int64_t shade = 0;
	const ot_err err = read_bounded_int(l, section, "shade", TRACER_FIRE_SHADE_MAX, &shade);
	if (err != OT_OK) {
		return err;
	}
	l->model->material_fire_shade[material] = (int32_t)shade;
	return OT_OK;
}

static OT_MUST_USE ot_err load_weathering(loader *l, const core_tbl_section *section, int32_t material)
{
	ot_err err = forbid(l, section, "shade");
	if (err != OT_OK) {
		return err;
	}
	for (int32_t w = 0; w < TRACER_WEATHERING_COUNT; w++) {
		err = read_amount(l, section, k_weathering[w], &l->model->material_weathering[material][w]);
		if (err != OT_OK) {
			return err;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_material(loader *l, const core_tbl_section *section)
{
	tracer_model *model = l->model;
	if (model->material_count == TRACER_MAX_MATERIALS) {
		return OT_ERR_MODEL_FULL;
	}
	const int32_t i = model->material_count;
	ot_err err = read_name(l, section, "ramp", &model->material_ramp[i]);
	if (err != OT_OK) {
		return err;
	}
	int32_t pattern = 0;
	err = read_choice(l, section, "pattern", k_patterns, COUNT(k_patterns), OT_ERR_MODEL_UNKNOWN_PATTERN, &pattern);
	if (err != OT_OK) {
		return err;
	}
	model->material_pattern[i] = (tracer_pattern)pattern;
	const bool glows = core_str_eq(model->material_ramp[i], k_tracer_fire_ramp);
	if (glows && pattern == TRACER_PATTERN_CAMO) {
		return OT_ERR_MODEL_FIRE_CAMO;
	}
	err = load_pattern_ramp(l, section, i);
	if (err != OT_OK) {
		return err;
	}
	int64_t seed = 0;
	err = read_bounded_int(l, section, "seed", SEED_MAX, &seed);
	if (err != OT_OK) {
		return err;
	}
	model->material_seed[i] = (uint32_t)seed;
	err = glows ? load_glow(l, section, i) : load_weathering(l, section, i);
	if (err != OT_OK) {
		return err;
	}
	model->material_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err load_half_size(loader *l, const core_tbl_section *section, tracer_vec3 *out)
{
	int64_t size[TRACER_AXES];
	const ot_err err = read_decimals(l, section, "size", size, TRACER_AXES);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		if (size[axis] <= 0) {
			return OT_ERR_MODEL_RANGE;
		}
		out->xyz[axis] = from_decimal(size[axis]) * k_half;
	}
	return OT_OK;
}

static int64_t entry(const int64_t *transform, int32_t row, int32_t col)
{
	return transform[(row * TRACER_AFFINE_COLUMNS) + col];
}

static int64_t adjugate(const int64_t *transform, int32_t row, int32_t col)
{
	const int32_t minor_row1 = (col + 1) % TRACER_AXES;
	const int32_t minor_row2 = (col + TRACER_AXES - 1) % TRACER_AXES;
	const int32_t minor_col1 = (row + 1) % TRACER_AXES;
	const int32_t minor_col2 = (row + TRACER_AXES - 1) % TRACER_AXES;
	return (entry(transform, minor_row1, minor_col1) * entry(transform, minor_row2, minor_col2)) -
		(entry(transform, minor_row1, minor_col2) * entry(transform, minor_row2, minor_col1));
}

static void invert(const int64_t *transform, int64_t det, const tracer_affine *to_model, tracer_affine *from_model)
{
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		double translation = 0.0;
		for (int32_t col = 0; col < TRACER_AXES; col++) {
			const double inverse_entry = (double)(adjugate(transform, row, col) * CORE_TBL_DECIMAL_SCALE) / (double)det;
			from_model->rows[row][col] = inverse_entry;
			translation -= inverse_entry * to_model->rows[col][TRACER_TRANSLATION];
		}
		from_model->rows[row][TRACER_TRANSLATION] = translation;
	}
}

static OT_MUST_USE ot_err load_transform(
	loader *l, const core_tbl_section *section, tracer_affine *to_model, tracer_affine *from_model)
{
	int64_t transform[TRANSFORM_VALUES];
	const ot_err err = read_decimals(l, section, "transform", transform, TRANSFORM_VALUES);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		for (int32_t col = 0; col < TRACER_AFFINE_COLUMNS; col++) {
			const int64_t value = entry(transform, row, col);
			to_model->rows[row][col] = from_decimal(value);
			const bool in_rotation = (bool)(col != TRACER_TRANSLATION);
			if (in_rotation && (value < -ROTATION_ENTRY_MAX || value > ROTATION_ENTRY_MAX)) {
				return OT_ERR_MODEL_TRANSFORM;
			}
		}
	}
	int64_t det = 0;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		det += entry(transform, 0, i) * adjugate(transform, i, 0);
	}
	if (det <= 0) {
		return OT_ERR_MODEL_TRANSFORM;
	}
	invert(transform, det, to_model, from_model);
	return OT_OK;
}

static OT_MUST_USE ot_err find_material(loader *l, const core_tbl_section *section, int32_t *out)
{
	core_str name;
	const ot_err err = read_name(l, section, "material", &name);
	if (err != OT_OK) {
		return err;
	}
	int32_t index = 0;
	for (int32_t s = 0; s < l->tbl->section_count; s++) {
		const core_tbl_section *other = &l->tbl->sections[s];
		if (!core_str_eq(other->kind, "material")) {
			continue;
		}
		if (core_str_same(other->name, name)) {
			*out = index;
			return OT_OK;
		}
		index++;
	}
	return OT_ERR_MODEL_UNKNOWN_MATERIAL;
}

static OT_MUST_USE ot_err load_part(loader *l, const core_tbl_section *section)
{
	tracer_model *model = l->model;
	if (model->part_count == TRACER_MAX_PARTS) {
		return OT_ERR_MODEL_FULL;
	}
	const int32_t i = model->part_count;
	int32_t shape = 0;
	ot_err err = read_choice(l, section, "shape", k_shapes, COUNT(k_shapes), OT_ERR_MODEL_UNKNOWN_SHAPE, &shape);
	if (err != OT_OK) {
		return err;
	}
	err = load_half_size(l, section, &model->part_half_size[i]);
	if (err != OT_OK) {
		return err;
	}
	err = load_transform(l, section, &model->part_to_model[i], &model->part_from_model[i]);
	if (err != OT_OK) {
		return err;
	}
	err = find_material(l, section, &model->part_material[i]);
	if (err != OT_OK) {
		return err;
	}
	model->part_shape[i] = (tracer_shape)shape;
	model->part_count++;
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
	ot_err err = read_choice(
		l, section, "kind", k_tracer_point_kinds, COUNT(k_tracer_point_kinds), OT_ERR_MODEL_UNKNOWN_POINT_KIND, &kind);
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
	{ "material", k_material_keys, load_material, COUNT(k_material_keys), true },
	{ "part", k_part_keys, load_part, COUNT(k_part_keys), true },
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
	if (l->model->part_count == 0) {
		return OT_ERR_MODEL_NO_PARTS;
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
	tracer_model model = { .directions = TRACER_DIRECTIONS, .outline = true, .light_scale = 1.0 };
	loader l = { .tbl = &tbl, .model = &model, .line = WHOLE_FILE_LINE };
	err = load_sections(&l);
	if (err != OT_OK) {
		*error_line = l.line;
		return err;
	}
	*out = model;
	return OT_OK;
}
