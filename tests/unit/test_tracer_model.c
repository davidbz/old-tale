#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEADER "[model]\nversion = 1\nground = -1.15\n"
#define PAINT_FIELDS \
	"ramp = olive\npattern = solid\nseed = 17\n" \
	"mud = 0.6\ndust = 0.3\nrust = 0.2\nscorch = 0\nsoot = 0\n"
#define PAINT "[material paint]\n" PAINT_FIELDS
#define IDENTITY "transform = 1 0 0 0 0 1 0 0 0 0 1 0\n"
#define PART_FIELDS "shape = box\nsize = 4.6 2.4 1.1\n" IDENTITY "material = paint\n"
#define HULL "[part hull]\n" PART_FIELDS
#define BOX_HEAD HEADER PAINT "[part hull]\nshape = box\nsize = 1 1 1\n"
#define TURNED_PART \
	"[part hull]\nshape = box\nsize = 1 1 1\n" \
	"transform = 0 -0.5 0 1 1 0 0 2 0 0 1 3\nmaterial = paint\n"
#define POINT_FIELDS "kind = smoke\nat = 0 0 0\n"
#define FLAME_HEAD HEADER "[material flame]\nramp = fire\npattern = solid\nseed = 1\n"
#define SOOTED_PAINT \
	"[material paint]\nramp = rust\npattern = solid\nseed = 59\n" \
	"mud = 0\ndust = 0\nrust = 0.2\nscorch = 0\nsoot = 0.85\n"
#define OLIVE_HEAD HEADER "[material paint]\nramp = olive\npattern = solid\n"
#define CONTRACT_MODEL "[model]\nversion = 1\nground = -1.15\n\n"
#define CONTRACT_MATERIAL \
	"[material hull_paint]\nramp = faction\npattern = camo\npattern_ramp = olive\n" \
	"seed = 17\nmud = 0.6\ndust = 0.3\nrust = 0.2\nscorch = 0\nsoot = 0\n\n"
#define CONTRACT_PART \
	"[part hull]\nshape = box\nsize = 4.6 2.4 1.1\n" \
	"transform = 1 0 0 0 0 1 0 0 0 0 1 0.55\nmaterial = hull_paint\n\n"
#define CONTRACT_POINT "[point turret_mount]\nkind = mount\nat = 0.2 0 1.15\n"

enum {
	UNTOUCHED_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	NO_FAILED_CASE = -1,
	FULL_TEXT = 8192,
	HEADER_LINES = 3,
	PAINT_LINES = 9,
	PART_LINES = 5,
	POINT_LINES = 3,
	AFTER_HEADER_LINE = HEADER_LINES + 1,
	AFTER_PAINT_LINE = AFTER_HEADER_LINE + PAINT_LINES,
	PART_LINE = AFTER_PAINT_LINE,
	SHAPE_LINE = PART_LINE + 1,
	SIZE_LINE = PART_LINE + 2,
	TRANSFORM_LINE = PART_LINE + 3,
	MATERIAL_LINE = PART_LINE + 4,
	AFTER_HULL_LINE = PART_LINE + PART_LINES,
	FIRE_SHADE = 5,
	FIRE_SEED = 3,
	CONTRACT_SEED = 17,
};

typedef struct load_case {
	const char *text;
	ot_err err;
	int32_t line;
} load_case;

typedef struct full_case {
	const char *base;
	int32_t base_lines;
	const char *kind;
	const char *fields;
	int32_t section_lines;
	int32_t capacity;
} full_case;

static const load_case k_errors[] = {
	{ HEADER "[turret gun]\n", OT_ERR_MODEL_UNKNOWN_SECTION, AFTER_HEADER_LINE },
	{ "[model base]\nversion = 1\nground = 0\n", OT_ERR_MODEL_SECTION_NAME, 1 },
	{ HEADER "[point]\nkind = mount\nat = 0 0 0\n", OT_ERR_MODEL_SECTION_NAME, AFTER_HEADER_LINE },
	{ HEADER "colour = red\n", OT_ERR_MODEL_UNKNOWN_KEY, AFTER_HEADER_LINE },
	{ HEADER "[point gun]\nkind = muzzle\n", OT_ERR_MODEL_MISSING_KEY, AFTER_HEADER_LINE },
	{ "[model]\nversion = 2\nground = 0\n", OT_ERR_MODEL_VERSION, 2 },
	{ HEADER "directions = 16\n", OT_ERR_MODEL_RANGE, AFTER_HEADER_LINE },
	{ HEADER "directions = 0\n", OT_ERR_MODEL_RANGE, AFTER_HEADER_LINE },
	{ HEADER "outline = 2\n", OT_ERR_MODEL_RANGE, AFTER_HEADER_LINE },
	{ HEADER "outline = yes\n", OT_ERR_TBL_VALUE, AFTER_HEADER_LINE },
	{ HEADER "light_scale = 1.0001\n", OT_ERR_MODEL_RANGE, AFTER_HEADER_LINE },
	{ HEADER "light_scale = -0.5\n", OT_ERR_MODEL_RANGE, AFTER_HEADER_LINE },
	{ CONTRACT_POINT, OT_ERR_MODEL_NO_MODEL_SECTION, 1 },
	{ HEADER PAINT, OT_ERR_MODEL_NO_PARTS, 1 },
	{ BOX_HEAD IDENTITY, OT_ERR_MODEL_MISSING_KEY, PART_LINE },
	{ HEADER PAINT "[part hull]\nshape = cone\n", OT_ERR_MODEL_UNKNOWN_SHAPE, SHAPE_LINE },
	{ HEADER PAINT "[part hull]\nshape = box\nsize = 1 0 1\n", OT_ERR_MODEL_RANGE, SIZE_LINE },
	{ HEADER PAINT "[part hull]\nshape = box\nsize = 1 1 -0.5\n", OT_ERR_MODEL_RANGE, SIZE_LINE },
	{ BOX_HEAD IDENTITY "material = steel\n", OT_ERR_MODEL_UNKNOWN_MATERIAL, MATERIAL_LINE },
	{ BOX_HEAD "transform = 0 0 0 0 0 0 0 0 0 0 0 0\n", OT_ERR_MODEL_TRANSFORM, TRANSFORM_LINE },
	{ BOX_HEAD "transform = 1 0 0 0 0 1 0 0 0 0 -1 0\n", OT_ERR_MODEL_TRANSFORM, TRANSFORM_LINE },
	{ BOX_HEAD "transform = 0.1 0.2 0.3 0 0.4 0.5 0.6 0 0.7 0.8 0.9 0\n", OT_ERR_MODEL_TRANSFORM, TRANSFORM_LINE },
	{ BOX_HEAD "transform = 1.0001 0 0 0 0 1 0 0 0 0 1 0\n", OT_ERR_MODEL_TRANSFORM, TRANSFORM_LINE },
	{ HEADER "[point gun]\nkind = light\n", OT_ERR_MODEL_UNKNOWN_POINT_KIND, AFTER_HEADER_LINE + 1 },
	{ HEADER PAINT "pattern_ramp = mud\n", OT_ERR_MODEL_KEY_NOT_ALLOWED, AFTER_PAINT_LINE },
	{ HEADER PAINT "shade = 3\n", OT_ERR_MODEL_KEY_NOT_ALLOWED, AFTER_PAINT_LINE },
	{ FLAME_HEAD "shade = 5\nmud = 0\n", OT_ERR_MODEL_KEY_NOT_ALLOWED, 9 },
	{ HEADER "[material paint]\nramp = olive\npattern = camo\nseed = 1\n", OT_ERR_MODEL_MISSING_KEY, 4 },
	{ HEADER "[material paint]\nramp = olive\npattern = stripes\n", OT_ERR_MODEL_UNKNOWN_PATTERN, 6 },
	{ HEADER "[material flame]\nramp = fire\npattern = camo\n", OT_ERR_MODEL_FIRE_CAMO, 6 },
	{ HEADER "[material paint]\nramp = olive\npattern = camo\npattern_ramp = fire\n", OT_ERR_MODEL_FIRE_CAMO, 7 },
	{ OLIVE_HEAD "seed = 2147483648\n", OT_ERR_MODEL_RANGE, 7 },
	{ OLIVE_HEAD "seed = -1\n", OT_ERR_MODEL_RANGE, 7 },
	{ OLIVE_HEAD "seed = 1\nmud = 0\ndust = 0\nrust = 0\nsoot = 0\n", OT_ERR_MODEL_MISSING_KEY, 4 },
	{ OLIVE_HEAD "seed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\n", OT_ERR_MODEL_MISSING_KEY, 4 },
	{ FLAME_HEAD "shade = 5\nsoot = 0\n", OT_ERR_MODEL_KEY_NOT_ALLOWED, 9 },
	{ OLIVE_HEAD "seed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\nsoot = 1.0001\n", OT_ERR_MODEL_RANGE, 12 },
	{ OLIVE_HEAD "seed = 1\nmud = 1.0001\n", OT_ERR_MODEL_RANGE, 8 },
	{ OLIVE_HEAD "seed = 1\nmud = -0.5\n", OT_ERR_MODEL_RANGE, 8 },
	{ FLAME_HEAD "shade = 8\n", OT_ERR_MODEL_RANGE, 8 },
	{ "[model]\nversion = one\nground = 0\n", OT_ERR_TBL_VALUE, 2 },
	{ HEADER "[material paint]\nramp = Olive\n", OT_ERR_TBL_VALUE, 5 },
	{ HEADER PAINT "[part hull]\nshape = box\nsize = 1 1\n", OT_ERR_TBL_VALUE, SIZE_LINE },
	{ OLIVE_HEAD "seed = 99999999999999999999\n", OT_ERR_TBL_RANGE, 7 },
	{ HEADER "[point gun]\nkind = muzzle\nat = 1 1\n", OT_ERR_TBL_VALUE, AFTER_HEADER_LINE + 2 },
	{ HEADER CONTRACT_POINT CONTRACT_POINT, OT_ERR_TBL_DUPLICATE_SECTION, AFTER_HEADER_LINE + POINT_LINES },
	{ HEADER PAINT HULL HULL, OT_ERR_TBL_DUPLICATE_SECTION, AFTER_HULL_LINE },
};

static const full_case k_full[] = {
	{ HEADER PAINT, HEADER_LINES + PAINT_LINES, "part", PART_FIELDS, PART_LINES, TRACER_MAX_PARTS },
	{ HEADER, HEADER_LINES, "material", PAINT_FIELDS, PAINT_LINES, TRACER_MAX_MATERIALS },
	{ HEADER, HEADER_LINES, "point", POINT_FIELDS, POINT_LINES, TRACER_MAX_POINTS },
};

static const char k_example[] = CONTRACT_MODEL CONTRACT_MATERIAL CONTRACT_PART CONTRACT_POINT;
static const tracer_vec3 k_example_half_size = { { 2.3, 1.2, 0.55 } };
static const tracer_vec3 k_example_mount = { { 0.2, 0, 1.15 } };
static const double k_example_ground = -1.15;
static const double k_example_hull_height = 0.55;
static const double k_example_weathering[TRACER_WEATHERING_COUNT] = { 0.6, 0.3, 0.2, 0 };
static const double k_no_weathering[TRACER_WEATHERING_COUNT] = { 0 };

static const char k_turned_text[] = HEADER PAINT TURNED_PART;
static const tracer_affine k_turned_to_model = { { { 0, -0.5, 0, 1 }, { 1, 0, 0, 2 }, { 0, 0, 1, 3 } } };
static const tracer_affine k_turned_from_model = { { { 0, 1, 0, -2 }, { -2, 0, 0, 2 }, { 0, 0, 1, -3 } } };

static const char k_sooted_text[] = HEADER SOOTED_PAINT HULL;
static const char k_tile_text[] = HEADER "directions = 1\noutline = 0\nlight_scale = 0.62\n" PAINT HULL;
static const double k_tile_light_scale = 0.62;
static const double k_sooted_weathering[TRACER_WEATHERING_COUNT] = { 0, 0, 0.2, 0, 0.85 };

static const char k_bad_point_text[] = HEADER "[point gun]\nkind = light\n";
static const char k_fire_text[] = HEADER "[material paint]\nramp = fire\npattern = solid\nseed = 3\nshade = 5\n" HULL;
static const char k_late_material_text[] = HEADER "[part hull]\n" PART_FIELDS "[material lead]\n" PAINT_FIELDS PAINT;

static ot_err load(const char *text, tracer_model *model, int32_t *line)
{
	return tracer_model_load(text, (int32_t)strlen(text), model, line);
}

static int load_ok(const char *text, tracer_model *model)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(text, model, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	return 0;
}

static bool same_doubles(const double *a, const double *b, int32_t count)
{
	for (int32_t i = 0; i < count; i++) {
		if (a[i] != b[i]) {
			return false;
		}
	}
	return true;
}

static bool same_vec3(tracer_vec3 a, tracer_vec3 b)
{
	return same_doubles(a.xyz, b.xyz, TRACER_AXES);
}

static bool same_affine(const tracer_affine *a, const tracer_affine *b)
{
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		if (!same_doubles(a->rows[row], b->rows[row], TRACER_AFFINE_COLUMNS)) {
			return false;
		}
	}
	return true;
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

static int check_error(const load_case *c)
{
	tracer_model model;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(c->text, &model, &line), c->err);
	OT_EXPECT_EQ_I64(line, c->line);
	return 0;
}

static int test_each_error_names_its_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_errors); i++) {
		const int64_t failed_case = check_error(&k_errors[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static int check_full(const full_case *c)
{
	char text[FULL_TEXT];
	int len = snprintf(text, sizeof(text), "%s", c->base);
	for (int32_t i = 0; i <= c->capacity && len > 0 && len < FULL_TEXT; i++) {
		len += snprintf(text + len, (size_t)(FULL_TEXT - len), "[%s s%d]\n%s", c->kind, (int)i, c->fields);
	}
	OT_EXPECT(len > 0 && len < FULL_TEXT);
	const load_case full = { text, OT_ERR_MODEL_FULL, c->base_lines + (c->capacity * c->section_lines) + 1 };
	return check_error(&full);
}

static int test_rejects_one_section_past_capacity(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_full); i++) {
		const int64_t failed_case = check_full(&k_full[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static int test_an_error_leaves_the_model_untouched(void)
{
	tracer_model model;
	memset(&model, UNTOUCHED_BYTE, sizeof(model));
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(k_bad_point_text, &model, &line), OT_ERR_MODEL_UNKNOWN_POINT_KIND);
	OT_EXPECT(is_untouched(&model, sizeof(model)));
	return 0;
}

static int test_reads_the_ground(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT(model.ground == k_example_ground);
	return 0;
}

static int test_draws_32_directions_outlined_in_full_light_by_default(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT_EQ_I64(model.directions, TRACER_DIRECTIONS);
	OT_EXPECT(model.outline);
	OT_EXPECT(model.light_scale == 1.0);
	return 0;
}

static int test_reads_the_directions_outline_and_light_scale(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_tile_text, &model), 0);
	OT_EXPECT_EQ_I64(model.directions, 1);
	OT_EXPECT(!model.outline);
	OT_EXPECT(model.light_scale == k_tile_light_scale);
	return 0;
}

static int test_reads_a_point(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT_EQ_I64(model.point_count, 1);
	OT_EXPECT(core_str_eq(model.point_name[0], "turret_mount"));
	OT_EXPECT_EQ_I64(model.point_kind[0], TRACER_POINT_MOUNT);
	OT_EXPECT(same_vec3(model.point_at[0], k_example_mount));
	return 0;
}

static int test_loads_the_contract_example(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT_EQ_I64(model.part_count, 1);
	OT_EXPECT_EQ_I64(model.material_count, 1);
	OT_EXPECT_EQ_I64(model.point_count, 1);
	return 0;
}

static int test_reads_a_part(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT_EQ_I64(model.part_shape[0], TRACER_SHAPE_BOX);
	OT_EXPECT_EQ_I64(model.part_material[0], 0);
	OT_EXPECT(same_vec3(model.part_half_size[0], k_example_half_size));
	OT_EXPECT(model.part_to_model[0].rows[TRACER_AXES - 1][TRACER_TRANSLATION] == k_example_hull_height);
	return 0;
}

static int test_inverts_the_transform(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_turned_text, &model), 0);
	OT_EXPECT(same_affine(&model.part_to_model[0], &k_turned_to_model));
	OT_EXPECT(same_affine(&model.part_from_model[0], &k_turned_from_model));
	return 0;
}

static int test_finds_a_material_written_after_its_part(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_late_material_text, &model), 0);
	OT_EXPECT_EQ_I64(model.part_material[0], 1);
	return 0;
}

static int test_reads_the_contract_ramps(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT(core_str_eq(model.material_ramp[0], "faction"));
	OT_EXPECT_EQ_I64(model.material_pattern[0], TRACER_PATTERN_CAMO);
	OT_EXPECT(core_str_eq(model.material_pattern_ramp[0], "olive"));
	return 0;
}

static int test_reads_the_contract_seed_and_weathering(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_example, &model), 0);
	OT_EXPECT_EQ_I64(model.material_count, 1);
	OT_EXPECT_EQ_I64(model.material_seed[0], CONTRACT_SEED);
	OT_EXPECT(same_doubles(model.material_weathering[0], k_example_weathering, TRACER_WEATHERING_COUNT));
	return 0;
}

static int test_reads_soot(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_sooted_text, &model), 0);
	OT_EXPECT(same_doubles(model.material_weathering[0], k_sooted_weathering, TRACER_WEATHERING_COUNT));
	return 0;
}

static int test_reads_a_fire_material(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load_ok(k_fire_text, &model), 0);
	OT_EXPECT_EQ_I64(model.material_fire_shade[0], FIRE_SHADE);
	OT_EXPECT_EQ_I64(model.material_seed[0], FIRE_SEED);
	OT_EXPECT_EQ_I64(model.material_pattern_ramp[0].len, 0);
	OT_EXPECT(same_doubles(model.material_weathering[0], k_no_weathering, TRACER_WEATHERING_COUNT));
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_error_names_its_line),
	OT_TEST_CASE(test_rejects_one_section_past_capacity),
	OT_TEST_CASE(test_an_error_leaves_the_model_untouched),
	OT_TEST_CASE(test_loads_the_contract_example),
	OT_TEST_CASE(test_reads_the_ground),
	OT_TEST_CASE(test_draws_32_directions_outlined_in_full_light_by_default),
	OT_TEST_CASE(test_reads_the_directions_outline_and_light_scale),
	OT_TEST_CASE(test_reads_a_part),
	OT_TEST_CASE(test_inverts_the_transform),
	OT_TEST_CASE(test_finds_a_material_written_after_its_part),
	OT_TEST_CASE(test_reads_a_point),
	OT_TEST_CASE(test_reads_the_contract_ramps),
	OT_TEST_CASE(test_reads_the_contract_seed_and_weathering),
	OT_TEST_CASE(test_reads_soot),
	OT_TEST_CASE(test_reads_a_fire_material),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
