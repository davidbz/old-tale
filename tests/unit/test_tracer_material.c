#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEAD "[model]\nversion = 1\nground = 0\n"
#define CLEAN "mud = 0\ndust = 0\nrust = 0\nscorch = 0\n"
#define SOLID "[material paint]\nramp = olive\npattern = solid\nseed = 17\n" CLEAN
#define CAMO(seed) "[material paint]\nramp = olive\npattern = camo\npattern_ramp = mud\nseed = " seed "\n" CLEAN
#define PART(transform) "[part box]\nshape = box\nsize = 6 6 6\ntransform = " transform "\nmaterial = paint\n"
#define AT_ORIGIN PART("1 0 0 0 0 1 0 0 0 0 1 3")
#define MOVED_AND_TURNED PART("0 -1 0 0.3 1 0 0 0.7 0 0 1 3.2")

enum {
	OLIVE_RAMP = 2,
	MUD_RAMP = 1,
	GRID = 40,
	GRID_POINTS = GRID * GRID,
	NEIGHBOR_PAIRS = 2 * GRID * (GRID - 1),
	AXIS_X = 0,
	PERCENT = 100,
	LEAST_SHARE_PERCENT = 25,
	MOST_CHANGES_PERCENT = 20,
};

static const tracer_ramps k_ramps = { .material = { OLIVE_RAMP }, .pattern = { MUD_RAMP } };
static const double k_lights[] = { 0.0, 0.25, 0.5, 1.0 };
static const double k_light = 0.5;
static const double k_shade_steps = TRACER_SHADES - 1;
static const double k_face_inset = 0.025;

static int load(const char *text, tracer_model *model)
{
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(text, (int32_t)strlen(text), model, &line), OT_OK);
	return 0;
}

/* A point on the part's +x face, i and j steps along its local y and z. */
static tracer_surface on_face(const tracer_model *model, int32_t i, int32_t j)
{
	const double half = model->part_half_size[0].xyz[AXIS_X];
	const double inner_half = half - k_face_inset;
	const double step = (inner_half + inner_half) / (GRID - 1);
	const double local[TRACER_AXES] = { half, ((double)i * step) - inner_half, ((double)j * step) - inner_half };
	const tracer_affine *to_model = &model->part_to_model[0];
	tracer_surface s = { .part = 0 };
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		s.point.xyz[row] = to_model->rows[row][TRACER_TRANSLATION];
		for (int32_t col = 0; col < TRACER_AXES; col++) {
			s.point.xyz[row] += to_model->rows[row][col] * local[col];
		}
		s.normal.xyz[row] = to_model->rows[row][AXIS_X];
	}
	return s;
}

static int32_t face_ramp(const tracer_model *model, int32_t i, int32_t j)
{
	const tracer_surface s = on_face(model, i, j);
	return tracer_paint_at(model, &k_ramps, &s, k_light).ramp;
}

static int test_the_light_picks_the_level_of_a_solid_material(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD SOLID AT_ORIGIN, &model), 0);
	const tracer_surface s = on_face(&model, 0, 0);
	for (size_t i = 0; i < OT_TEST_COUNT(k_lights); i++) {
		const tracer_paint paint = tracer_paint_at(&model, &k_ramps, &s, k_lights[i]);
		OT_EXPECT_EQ_I64(paint.ramp, OLIVE_RAMP);
		OT_EXPECT(paint.level == k_lights[i] * k_shade_steps);
	}
	return 0;
}

static int32_t count_ramp(const tracer_model *model, int32_t ramp)
{
	int32_t count = 0;
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 0; i < GRID; i++) {
			count += face_ramp(model, i, j) == ramp ? 1 : 0;
		}
	}
	return count;
}

static int32_t count_changes(const tracer_model *model)
{
	int32_t changes = 0;
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 1; i < GRID; i++) {
			changes += face_ramp(model, i, j) != face_ramp(model, i - 1, j) ? 1 : 0;
			changes += face_ramp(model, j, i) != face_ramp(model, j, i - 1) ? 1 : 0;
		}
	}
	return changes;
}

static int test_camo_paints_both_ramps_in_patches(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD CAMO("17") AT_ORIGIN, &model), 0);
	const int32_t olive = count_ramp(&model, OLIVE_RAMP);
	const int32_t mud = count_ramp(&model, MUD_RAMP);
	OT_EXPECT_EQ_I64(olive + mud, GRID_POINTS);
	OT_EXPECT(olive * PERCENT >= LEAST_SHARE_PERCENT * GRID_POINTS);
	OT_EXPECT(mud * PERCENT >= LEAST_SHARE_PERCENT * GRID_POINTS);
	OT_EXPECT(count_changes(&model) * PERCENT <= MOST_CHANGES_PERCENT * NEIGHBOR_PAIRS);
	return 0;
}

static bool same_pattern(const tracer_model *a, const tracer_model *b)
{
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 0; i < GRID; i++) {
			if (face_ramp(a, i, j) != face_ramp(b, i, j)) {
				return false;
			}
		}
	}
	return true;
}

static int test_camo_moves_with_its_part(void)
{
	tracer_model at_origin;
	tracer_model moved;
	OT_EXPECT_EQ_I64(load(HEAD CAMO("17") AT_ORIGIN, &at_origin), 0);
	OT_EXPECT_EQ_I64(load(HEAD CAMO("17") MOVED_AND_TURNED, &moved), 0);
	OT_EXPECT(same_pattern(&at_origin, &moved));
	return 0;
}

static int test_the_seed_picks_the_pattern(void)
{
	tracer_model first;
	tracer_model second;
	OT_EXPECT_EQ_I64(load(HEAD CAMO("17") AT_ORIGIN, &first), 0);
	OT_EXPECT_EQ_I64(load(HEAD CAMO("18") AT_ORIGIN, &second), 0);
	OT_EXPECT(!same_pattern(&first, &second));
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_the_light_picks_the_level_of_a_solid_material),
	OT_TEST_CASE(test_camo_paints_both_ramps_in_patches),
	OT_TEST_CASE(test_camo_moves_with_its_part),
	OT_TEST_CASE(test_the_seed_picks_the_pattern),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
