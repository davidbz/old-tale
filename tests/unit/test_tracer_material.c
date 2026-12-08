#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEAD "[model]\nversion = 1\nground = 0\n"
#define AMOUNTS(mud, dust, rust, scorch, soot) \
	"mud = " mud "\ndust = " dust "\nrust = " rust "\nscorch = " scorch "\nsoot = " soot "\n"
#define CLEAN AMOUNTS("0", "0", "0", "0", "0")
#define SOLID "[material paint]\nramp = olive\npattern = solid\nseed = 17\n" CLEAN
#define CAMO(seed) "[material paint]\nramp = olive\npattern = camo\npattern_ramp = faction\nseed = " seed "\n" CLEAN
#define WEATHERED(amounts) "[material paint]\nramp = olive\npattern = solid\nseed = 17\n" amounts
#define WEATHERED_CAMO \
	"[material paint]\nramp = olive\npattern = camo\npattern_ramp = faction\nseed = 17\n" AMOUNTS( \
		"0", "0", "0.3", "0.2", "0")
#define PART(transform) "[part box]\nshape = box\nsize = 6 6 6\ntransform = " transform "\nmaterial = paint\n"
#define AT_ORIGIN PART("1 0 0 0 0 1 0 0 0 0 1 3")
#define MOVED_AND_TURNED PART("0 -1 0 0.3 1 0 0 0.7 0 0 1 3.2")
#define TILTED PART("1 0 0 0 0 0.8 -0.6 0 0 0.6 0.8 3")
#define TEN_CAMO_PATCHES_ACROSS \
	"[part box]\nshape = box\nsize = 18 18 18\ntransform = 1 0 0 0 0 1 0 0 0 0 1 9\nmaterial = paint\n"

enum {
	GREY_RAMP = 0,
	MUD_RAMP = 1,
	OLIVE_RAMP = 2,
	RUST_RAMP = 3,
	FACTION_RAMP = 4,
	GRID = 40,
	GRID_POINTS = GRID * GRID,
	NEIGHBOR_PAIRS = 2 * GRID * (GRID - 1),
	AXIS_X = 0,
	AXIS_Y = 1,
	AXIS_Z = 2,
	STREAKS_TIMES_LONGER = 3,
	DUST_DARKEST_SHADE = CORE_PALETTE_SHADES / 2,
	FIRST_ACROSS = 1,
	SECOND_ACROSS = 2,
	PERCENT = 100,
	LEAST_SHARE_PERCENT = 25,
	MOST_CHANGES_PERCENT = 20,
	SECOND_RAMP_LEAST_PERCENT = 5,
	SECOND_RAMP_MOST_PERCENT = 25,
};

static const tracer_ramps k_ramps = {
	.material = { OLIVE_RAMP },
	.pattern = { FACTION_RAMP },
	.mud = MUD_RAMP,
	.rust = RUST_RAMP,
	.grey = GREY_RAMP,
};
static const double k_lights[] = { 0.0, 0.25, 0.5, 1.0 };
static const double k_light = 0.5;
static const double k_shade_steps = CORE_PALETTE_SHADES - 1;
static const double k_face_inset = 0.025;
static const double k_walk_start_m = -2.0;
static const double k_walk_spacing_m = 0.1;
static const double k_walk_step_m = 0.05;
static const double k_tilt_cos = 0.8;
static const double k_tilt_sin = 0.6;
static const double k_dust_darkest_level = DUST_DARKEST_SHADE;
static const double k_mud_band_m = 0.4;
static const double k_mud_reach_m = 1.2;
static const double k_cube_m = 6.0;
static const double k_half_scorched = 0.5;
static const double k_soot_darkest_level = 1.0;
static const double k_soot_brightest_level = 4.4;

typedef struct face {
	int32_t axis;
	double side;
} face;

static const face k_east = { AXIS_X, 1.0 };
static const face k_top = { AXIS_Z, 1.0 };
static const face k_bottom = { AXIS_Z, -1.0 };

static int load(const char *text, tracer_model *model)
{
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(text, (int32_t)strlen(text), model, &line), OT_OK);
	return 0;
}

static tracer_surface surface_at(const tracer_model *model, face f, const double local[TRACER_AXES])
{
	const tracer_affine *to_model = &model->part_to_model[0];
	tracer_surface s = { .part = 0 };
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		s.point.xyz[row] = to_model->rows[row][TRACER_TRANSLATION];
		for (int32_t col = 0; col < TRACER_AXES; col++) {
			s.point.xyz[row] += to_model->rows[row][col] * local[col];
		}
		s.normal.xyz[row] = f.side * to_model->rows[row][f.axis];
	}
	return s;
}

/* A point on a face of the part, i and j steps along the next two local axes. */
static tracer_surface on_face(const tracer_model *model, face f, int32_t i, int32_t j)
{
	const double half = model->part_half_size[0].xyz[f.axis];
	const double inner_half = half - k_face_inset;
	const double step = (inner_half + inner_half) / (GRID - 1);
	double local[TRACER_AXES];
	local[f.axis] = f.side * half;
	local[(f.axis + FIRST_ACROSS) % TRACER_AXES] = ((double)i * step) - inner_half;
	local[(f.axis + SECOND_ACROSS) % TRACER_AXES] = ((double)j * step) - inner_half;
	return surface_at(model, f, local);
}

static tracer_paint paint_on(const tracer_model *model, face f, int32_t i, int32_t j)
{
	const tracer_surface s = on_face(model, f, i, j);
	return tracer_paint_at(model, &k_ramps, &s, k_light);
}

static int32_t face_ramp(const tracer_model *model, int32_t i, int32_t j)
{
	return paint_on(model, k_east, i, j).ramp;
}

static int test_the_light_picks_the_level_of_a_solid_material(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD SOLID AT_ORIGIN, &model), 0);
	const tracer_surface s = on_face(&model, k_east, 0, 0);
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

static int test_camo_paints_its_second_ramp_in_a_few_large_patches(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD CAMO("17") TEN_CAMO_PATCHES_ACROSS, &model), 0);
	const int32_t olive = count_ramp(&model, OLIVE_RAMP);
	const int32_t second = count_ramp(&model, FACTION_RAMP);
	OT_EXPECT_EQ_I64(olive + second, GRID_POINTS);
	OT_EXPECT(second * PERCENT >= SECOND_RAMP_LEAST_PERCENT * GRID_POINTS);
	OT_EXPECT(second * PERCENT <= SECOND_RAMP_MOST_PERCENT * GRID_POINTS);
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

static int test_camo_and_weathering_move_with_their_part(void)
{
	tracer_model at_origin;
	tracer_model moved;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED_CAMO AT_ORIGIN, &at_origin), 0);
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED_CAMO MOVED_AND_TURNED, &moved), 0);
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

static int32_t mud_between(const tracer_model *model, double low_m, double high_m)
{
	int32_t count = 0;
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 0; i < GRID; i++) {
			const double z = on_face(model, k_east, i, j).point.xyz[AXIS_Z];
			const bool in_band = (bool)(z >= low_m && z < high_m);
			count += in_band && paint_on(model, k_east, i, j).ramp == MUD_RAMP ? 1 : 0;
		}
	}
	return count;
}

static int test_mud_is_heavier_toward_the_ground(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("1", "0", "0", "0", "0")) AT_ORIGIN, &model), 0);
	const int32_t low = mud_between(&model, 0.0, k_mud_band_m);
	const int32_t middle = mud_between(&model, k_mud_band_m, k_mud_band_m + k_mud_band_m);
	const int32_t high = mud_between(&model, k_mud_band_m + k_mud_band_m, k_mud_reach_m);
	OT_EXPECT(low > middle && middle > high);
	OT_EXPECT_EQ_I64(mud_between(&model, k_mud_reach_m, k_cube_m), 0);
	return 0;
}

static int32_t count_dust(const tracer_model *model, face f)
{
	int32_t count = 0;
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 0; i < GRID; i++) {
			const tracer_paint paint = paint_on(model, f, i, j);
			count += paint.ramp == MUD_RAMP && paint.level >= k_dust_darkest_level ? 1 : 0;
		}
	}
	return count;
}

static int test_dust_settles_in_light_mud_on_upward_faces(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0.5", "0", "0", "0")) AT_ORIGIN, &model), 0);
	OT_EXPECT(count_dust(&model, k_top) * PERCENT >= LEAST_SHARE_PERCENT * GRID_POINTS);
	OT_EXPECT_EQ_I64(count_ramp(&model, MUD_RAMP), 0);
	OT_EXPECT_EQ_I64(count_dust(&model, k_bottom), 0);
	return 0;
}

static bool rusty_at(const tracer_model *model, double y, double z)
{
	const double local[TRACER_AXES] = { model->part_half_size[0].xyz[AXIS_X], y, z };
	const tracer_surface s = surface_at(model, k_east, local);
	return (bool)(tracer_paint_at(model, &k_ramps, &s, k_light).ramp == RUST_RAMP);
}

/* Steps of k_walk_step_m along (dy, dz) on the +x face, from a grid of points. */
static int32_t rust_changes(const tracer_model *model, double dy, double dz)
{
	int32_t changes = 0;
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 0; i < GRID; i++) {
			const double y = k_walk_start_m + ((double)i * k_walk_spacing_m);
			const double z = k_walk_start_m + ((double)j * k_walk_spacing_m);
			const bool next = rusty_at(model, y + (dy * k_walk_step_m), z + (dz * k_walk_step_m));
			changes += rusty_at(model, y, z) != next ? 1 : 0;
		}
	}
	return changes;
}

static int test_rust_streaks_run_down_the_model(void)
{
	tracer_model upright;
	tracer_model tilted;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0", "0.5", "0", "0")) AT_ORIGIN, &upright), 0);
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0", "0.5", "0", "0")) TILTED, &tilted), 0);
	OT_EXPECT(count_ramp(&upright, RUST_RAMP) > 0);
	OT_EXPECT(rust_changes(&upright, 0.0, 1.0) * STREAKS_TIMES_LONGER < rust_changes(&upright, 1.0, 0.0));
	const int32_t down_the_tilt = rust_changes(&tilted, k_tilt_sin, k_tilt_cos);
	OT_EXPECT(down_the_tilt * STREAKS_TIMES_LONGER < rust_changes(&tilted, -k_tilt_cos, k_tilt_sin));
	return 0;
}

static int32_t count_paint(const tracer_model *model, tracer_paint paint)
{
	int32_t count = 0;
	for (int32_t j = 0; j < GRID; j++) {
		for (int32_t i = 0; i < GRID; i++) {
			const tracer_paint here = paint_on(model, k_east, i, j);
			count += here.ramp == paint.ramp && here.level == paint.level ? 1 : 0;
		}
	}
	return count;
}

static int test_full_scorch_is_the_darkest_grey(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0", "0", "1", "0")) AT_ORIGIN, &model), 0);
	const tracer_paint darkest_grey = { .ramp = GREY_RAMP, .level = 0.0 };
	OT_EXPECT_EQ_I64(count_paint(&model, darkest_grey), GRID_POINTS);
	return 0;
}

static int test_half_scorch_halves_the_light_on_grey(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0", "0", "0.5", "0")) AT_ORIGIN, &model), 0);
	const tracer_paint half_lit_grey = { .ramp = GREY_RAMP, .level = k_light * k_shade_steps * k_half_scorched };
	const tracer_paint lit_olive = { .ramp = OLIVE_RAMP, .level = k_light * k_shade_steps };
	const int32_t scorched = count_paint(&model, half_lit_grey);
	OT_EXPECT(scorched > 0);
	OT_EXPECT_EQ_I64(scorched + count_paint(&model, lit_olive), GRID_POINTS);
	return 0;
}

static bool darker_in_less_light(const tracer_model *model, const tracer_surface *s)
{
	double darker = -1.0;
	for (size_t i = 0; i < OT_TEST_COUNT(k_lights); i++) {
		const tracer_paint paint = tracer_paint_at(model, &k_ramps, s, k_lights[i]);
		if (paint.ramp != GREY_RAMP || paint.level <= darker) {
			return false;
		}
		darker = paint.level;
	}
	return true;
}

static int test_soot_paints_dark_grey_by_the_light(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0", "0", "0", "1")) AT_ORIGIN, &model), 0);
	const tracer_surface s = on_face(&model, k_east, 0, 0);
	OT_EXPECT(darker_in_less_light(&model, &s));
	OT_EXPECT(tracer_paint_at(&model, &k_ramps, &s, 0.0).level == k_soot_darkest_level);
	OT_EXPECT(tracer_paint_at(&model, &k_ramps, &s, 1.0).level == k_soot_brightest_level);
	return 0;
}

static int test_soot_wins_over_scorch(void)
{
	tracer_model sooted;
	tracer_model scorched_too;
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("0", "0", "0", "0", "1")) AT_ORIGIN, &sooted), 0);
	OT_EXPECT_EQ_I64(load(HEAD WEATHERED(AMOUNTS("1", "1", "1", "1", "1")) AT_ORIGIN, &scorched_too), 0);
	const tracer_paint soot = paint_on(&sooted, k_east, 0, 0);
	OT_EXPECT_EQ_I64(count_paint(&scorched_too, soot), GRID_POINTS);
	return 0;
}

static bool has_its_own_layer(int32_t kind)
{
	const tracer_noise_layer layer = k_tracer_weathering_layer[kind];
	if (layer == TRACER_LAYER_CAMO || layer >= TRACER_NOISE_LAYERS) {
		return false;
	}
	for (int32_t other = 0; other < TRACER_WEATHERING_COUNT; other++) {
		if (other != kind && k_tracer_weathering_layer[other] == layer) {
			return false;
		}
	}
	return true;
}

static int test_every_weathering_kind_has_its_own_noise_layer(void)
{
	for (int32_t kind = 0; kind < TRACER_WEATHERING_COUNT; kind++) {
		OT_EXPECT(has_its_own_layer(kind));
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_the_light_picks_the_level_of_a_solid_material),
	OT_TEST_CASE(test_camo_paints_its_second_ramp_in_a_few_large_patches),
	OT_TEST_CASE(test_camo_and_weathering_move_with_their_part),
	OT_TEST_CASE(test_the_seed_picks_the_pattern),
	OT_TEST_CASE(test_mud_is_heavier_toward_the_ground),
	OT_TEST_CASE(test_dust_settles_in_light_mud_on_upward_faces),
	OT_TEST_CASE(test_rust_streaks_run_down_the_model),
	OT_TEST_CASE(test_full_scorch_is_the_darkest_grey),
	OT_TEST_CASE(test_half_scorch_halves_the_light_on_grey),
	OT_TEST_CASE(test_soot_paints_dark_grey_by_the_light),
	OT_TEST_CASE(test_soot_wins_over_scorch),
	OT_TEST_CASE(test_every_weathering_kind_has_its_own_noise_layer),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
