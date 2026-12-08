#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEAD "[model]\nversion = 1\nground = 0\n"
#define WEATHERING "seed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\nsoot = 0\n"
#define PAINT "[material paint]\nramp = olive\npattern = solid\n" WEATHERING
#define EMBERS "[material embers]\nramp = fire\npattern = solid\nseed = 1\nshade = 0\n"
#define FLAME "[material flame]\nramp = fire\npattern = solid\nseed = 1\nshade = 7\n"
#define MATERIALS PAINT EMBERS FLAME
#define PART(name, shape, size, x, y, z, material) \
	"[part " name "]\nshape = " shape "\nsize = " size "\ntransform = 1 0 0 " x " 0 1 0 " y " 0 0 1 " z \
	"\nmaterial = " material "\n"
/* An ellipsoid 0.4 px across on screen, which covers one sample. */
#define BEAD "0.0354 0.0354 0.0354"
#define BOX HEAD MATERIALS PART("box", "box", "2 2 2", "0", "0", "1", "paint")
#define TURNED_BOX(transform) \
	HEAD MATERIALS "[part box]\nshape = box\nsize = 3 3 2\ntransform = " transform "\nmaterial = paint\n"
#define SIDE_AT_2_495 TURNED_BOX("0.9902 0.1397 0 0 -0.1397 0.9902 0 0 0 0 1 1")
#define SIDE_AT_2_505 TURNED_BOX("0.9893 0.146 0 0 -0.146 0.9893 0 0 0 0 1 1")
#define TOP_AT_6_72 TURNED_BOX("1 0 0 0 0 0.9336 0.3584 0 0 -0.3584 0.9336 1")
#define SLAB_TILTED_20_WEST \
	"[part slab]\nshape = box\nsize = 4 3 0.2\ntransform = 1 0 0 0 0 0.9397 0.342 0 0 -0.342 0.9397 0.6\n" \
	"material = paint\n"
#define WALL_ON_SLAB HEAD MATERIALS SLAB_TILTED_20_WEST PART("wall", "box", "4 0.2 2", "0", "1.2", "1.25", "paint")
/* 2000 m toward the camera of direction 0 from the origin, 2 px below it on screen. */
#define FAR_BOX HEAD MATERIALS PART("box", "box", "2 2 2", "-1225", "-1225", "1000", "paint")

enum {
	PAINT_RAMP = 2,
	FIRE_RAMP = 5,
	GREY_RAMP = 3,
	GROUND_SHADOW = TRACER_FIRST_RAMP_COLOR + (TRACER_SHADES * GREY_RAMP),
	FLAME_SHADE = 7,
	CELL_WIDTH = 64,
	CELL_HEIGHT = 56,
	CELL_PIXELS = CELL_WIDTH * CELL_HEIGHT,
	ANCHOR_X = 32,
	ANCHOR_Y = 36,
	SHIFT_X = 3,
	SHIFT_Y = 2,
	MARGIN = 5,
	WIDE_STRIDE = CELL_WIDTH + SHIFT_X + MARGIN,
	WIDE_PIXELS = WIDE_STRIDE * (CELL_HEIGHT + SHIFT_Y),
	UNTOUCHED = 0xa5,
	WINDOW = 4,
	WINDOW_PIXELS = WINDOW * WINDOW,
	EDGE_ROW = -15,
	FAR_BOX_ROW = 2,
	NORTH = 0,
	OBLIQUE = 5,
};

typedef struct window_case {
	const char *name;
	const char *model;
	int32_t x;
	int32_t y;
	int32_t shade;
} window_case;

typedef struct ground_case {
	const char *name;
	int32_t direction;
	int32_t x;
	int32_t y;
	uint8_t shadow;
} ground_case;

typedef struct pixel_case {
	const char *name;
	int32_t x;
	int32_t y;
	uint8_t value;
} pixel_case;

/* A side gets half the sky, 0.65 × 0.5 × 7 = 2.275 shades, and the south side
 * turned to face a share f of the way west adds (0.35 f cos 50°) × 7 of sun.
 * The top gets the whole sky and the sun 50° up, (0.65 + 0.35 sin 50°) × 7 =
 * 6.43, and a top tilted 21° west gets 6.72, the most any surface can get.
 * The slab, tilted 20° west, gets (0.65 (1 + cos 20°) / 2) × 7 = 4.41 of sky
 * and up to (0.35 cos 20°) × 7 = 2.30 of sun. */
static const window_case k_windows[] = {
	{ "top", BOX, -2, -21, 6 },
	{ "south side", BOX, -10, -8, 2 },
	{ "east side, away from the sun", BOX, 7, -8, 2 },
	{ "south side turned to 2.495", SIDE_AT_2_495, -20, -8, 2 },
	{ "south side turned to 2.505", SIDE_AT_2_505, -20, -8, 3 },
	{ "top tilted to 6.72", TOP_AT_6_72, -8, -23, 7 },
	{ "slab behind the wall", WALL_ON_SLAB, -4, -10, 4 },
	{ "slab in the sun", WALL_ON_SLAB, 8, -10, 7 },
};

/* The ground around the box near its shadow's edge, named by how many of the
 * 16 shadow rays the box blocks. */
static const ground_case k_shadow_edge[] = {
	{ "14 of 16 blocked", NORTH, 20, 9, GROUND_SHADOW },
	{ "9 of 16 blocked", NORTH, 21, 10, GROUND_SHADOW },
	{ "8 of 16 blocked", OBLIQUE, 25, 5, GROUND_SHADOW },
	{ "7 of 16 blocked", NORTH, 21, 2, TRACER_TRANSPARENT },
	{ "5 of 16 blocked", NORTH, 21, 11, TRACER_TRANSPARENT },
	{ "2 of 16 blocked", NORTH, 22, 11, TRACER_TRANSPARENT },
	{ "west of the box", NORTH, -20, -10, TRACER_TRANSPARENT },
	{ "east of the box", NORTH, 12, 6, GROUND_SHADOW },
};

/* The slab where the wall hides part of the sun. A hard shadow would show
 * only shades 4 and 7 here. From 2 to 8 blocked rays give shade 6, and from
 * 9 to 15 give shade 5. */
static const pixel_case k_penumbra[] = {
	{ "9 of 16 blocked", 2, -8, 5 },
	{ "7 of 16 blocked", 16, -15, 6 },
	{ "2 of 16 blocked", 17, -15, 6 },
};

static const tracer_ramps k_ramps = {
	.material = { PAINT_RAMP, FIRE_RAMP, FIRE_RAMP },
	.pattern = { PAINT_RAMP, FIRE_RAMP, FIRE_RAMP },
	.grey = GREY_RAMP,
};

typedef struct render {
	uint8_t color[CELL_PIXELS];
	uint8_t shadow[CELL_PIXELS];
} render;

static uint8_t color_of(int32_t ramp, int32_t shade)
{
	return (uint8_t)(TRACER_FIRST_RAMP_COLOR + (TRACER_SHADES * ramp) + shade);
}

static int render_model_in(const char *text, int32_t direction, uint8_t *color, uint8_t *shadow)
{
	tracer_model model;
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(text, (int32_t)strlen(text), &model, &line), OT_OK);
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	const tracer_cell cell = {
		.width = CELL_WIDTH,
		.height = CELL_HEIGHT,
		.stride = CELL_WIDTH,
		.anchor_x = ANCHOR_X,
		.anchor_y = ANCHOR_Y,
		.color = color,
		.shadow = shadow,
	};
	tracer_render(&model, &k_ramps, &cameras[direction], &cell);
	return 0;
}

static int render_model(const char *text, uint8_t *color, uint8_t *shadow)
{
	return render_model_in(text, NORTH, color, shadow);
}

static int32_t at(int32_t x, int32_t y)
{
	return ((y + ANCHOR_Y) * CELL_WIDTH) + x + ANCHOR_X;
}

static int32_t count_in_window(const render *r, const window_case *c, uint8_t color)
{
	int32_t count = 0;
	for (int32_t y = c->y; y < c->y + WINDOW; y++) {
		for (int32_t x = c->x; x < c->x + WINDOW; x++) {
			count += r->color[at(x, y)] == color ? 1 : 0;
		}
	}
	return count;
}

static int check_window(const window_case *c)
{
	render r;
	OT_EXPECT_EQ_I64(render_model(c->model, r.color, r.shadow), 0);
	OT_EXPECT_EQ_I64(count_in_window(&r, c, color_of(PAINT_RAMP, c->shade)), WINDOW_PIXELS);
	return 0;
}

static int test_a_flat_face_is_the_shade_nearest_its_light(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_windows); i++) {
		if (check_window(&k_windows[i]) != 0) {
			(void)fprintf(stderr, "window: %s\n", k_windows[i].name);
			return 1;
		}
	}
	return 0;
}

static int test_a_pixel_is_opaque_when_half_its_samples_hit(void)
{
	render r;
	const char *eight_of_16 = HEAD MATERIALS PART("box", "box", "2 2 2", "2.07", "0", "1", "paint");
	OT_EXPECT_EQ_I64(render_model(eight_of_16, r.color, r.shadow), 0);
	OT_EXPECT(r.color[at(0, EDGE_ROW)] != TRACER_TRANSPARENT);
	const char *seven_of_16 = HEAD MATERIALS PART("box", "box", "2 2 2", "2.08", "0", "1", "paint")
		PART("bead1", "ellipsoid", BEAD, "-1.3645", "-1.3801", "2.6386", "paint")
			PART("bead2", "ellipsoid", BEAD, "-1.3488", "-1.3957", "2.6386", "paint")
				PART("bead3", "ellipsoid", BEAD, "-1.3723", "-1.3879", "2.6195", "paint");
	OT_EXPECT_EQ_I64(render_model(seven_of_16, r.color, r.shadow), 0);
	OT_EXPECT_EQ_I64(r.color[at(0, EDGE_ROW)], TRACER_TRANSPARENT);
	OT_EXPECT(r.color[at(1, EDGE_ROW)] != TRACER_TRANSPARENT);
	return 0;
}

static int test_a_pixel_shows_the_hit_nearest_its_center(void)
{
	render r;
	const char *bead_before_box = HEAD MATERIALS PART("box", "box", "2 2 2", "0", "0", "1", "embers")
		PART("bead", "ellipsoid", "0.0495 0.0495 0.0495", "-1.3527", "-1.4152", "2.6099", "flame");
	OT_EXPECT_EQ_I64(render_model(bead_before_box, r.color, r.shadow), 0);
	OT_EXPECT_EQ_I64(r.color[at(0, EDGE_ROW)], color_of(FIRE_RAMP, FLAME_SHADE));
	OT_EXPECT_EQ_I64(r.color[at(1, EDGE_ROW)], color_of(FIRE_RAMP, 0));
	return 0;
}

static int test_fire_glows_in_its_one_shade(void)
{
	render r;
	OT_EXPECT_EQ_I64(
		render_model(HEAD MATERIALS PART("box", "box", "2 2 2", "0", "0", "1", "flame"), r.color, r.shadow), 0);
	int32_t opaque = 0;
	for (int32_t i = 0; i < CELL_PIXELS; i++) {
		OT_EXPECT(r.color[i] == TRACER_TRANSPARENT || r.color[i] == color_of(FIRE_RAMP, FLAME_SHADE));
		opaque += r.color[i] == TRACER_TRANSPARENT ? 0 : 1;
	}
	OT_EXPECT(opaque > 0);
	return 0;
}

static int test_a_part_casts_a_soft_shadow(void)
{
	render r;
	OT_EXPECT_EQ_I64(render_model(WALL_ON_SLAB, r.color, r.shadow), 0);
	for (size_t i = 0; i < OT_TEST_COUNT(k_penumbra); i++) {
		const pixel_case *c = &k_penumbra[i];
		if (r.color[at(c->x, c->y)] != color_of(PAINT_RAMP, c->value)) {
			(void)fprintf(stderr, "penumbra pixel: %s\n", c->name);
			return 1;
		}
	}
	return 0;
}

static int test_ground_is_shadowed_when_half_the_rays_are_blocked(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_shadow_edge); i++) {
		const ground_case *c = &k_shadow_edge[i];
		render r;
		OT_EXPECT_EQ_I64(render_model_in(BOX, c->direction, r.color, r.shadow), 0);
		if (r.shadow[at(c->x, c->y)] != c->shadow) {
			(void)fprintf(stderr, "ground pixel: %s\n", c->name);
			return 1;
		}
	}
	return 0;
}

static int test_geometry_far_toward_the_camera_renders(void)
{
	render r;
	OT_EXPECT_EQ_I64(render_model(FAR_BOX, r.color, r.shadow), 0);
	OT_EXPECT(r.color[at(0, FAR_BOX_ROW)] != TRACER_TRANSPARENT);
	return 0;
}

static bool is_shifted(const uint8_t *moved, const uint8_t *original)
{
	for (int32_t y = 0; y < CELL_HEIGHT; y++) {
		for (int32_t x = 0; x < CELL_WIDTH; x++) {
			if (moved[((y + SHIFT_Y) * WIDE_STRIDE) + x + SHIFT_X] != original[(y * CELL_WIDTH) + x]) {
				return false;
			}
		}
	}
	return true;
}

static bool stays_in_its_rows(const uint8_t *moved)
{
	for (int32_t y = 0; y < CELL_HEIGHT + SHIFT_Y; y++) {
		if (moved[((y + 1) * WIDE_STRIDE) - 1] != UNTOUCHED) {
			return false;
		}
	}
	return true;
}

static int test_moving_the_anchor_moves_the_same_image(void)
{
	render r;
	OT_EXPECT_EQ_I64(render_model(WALL_ON_SLAB, r.color, r.shadow), 0);
	tracer_model model;
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(WALL_ON_SLAB, (int32_t)strlen(WALL_ON_SLAB), &model, &line), OT_OK);
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	uint8_t color[WIDE_PIXELS];
	uint8_t shadow[WIDE_PIXELS];
	memset(color, UNTOUCHED, sizeof color);
	memset(shadow, UNTOUCHED, sizeof shadow);
	const tracer_cell moved = {
		.width = CELL_WIDTH + SHIFT_X,
		.height = CELL_HEIGHT + SHIFT_Y,
		.stride = WIDE_STRIDE,
		.anchor_x = ANCHOR_X + SHIFT_X,
		.anchor_y = ANCHOR_Y + SHIFT_Y,
		.color = color,
		.shadow = shadow,
	};
	tracer_render(&model, &k_ramps, &cameras[NORTH], &moved);
	OT_EXPECT(is_shifted(color, r.color) && is_shifted(shadow, r.shadow));
	OT_EXPECT(stays_in_its_rows(color) && stays_in_its_rows(shadow));
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_a_flat_face_is_the_shade_nearest_its_light),
	OT_TEST_CASE(test_a_pixel_is_opaque_when_half_its_samples_hit),
	OT_TEST_CASE(test_a_pixel_shows_the_hit_nearest_its_center),
	OT_TEST_CASE(test_fire_glows_in_its_one_shade),
	OT_TEST_CASE(test_a_part_casts_a_soft_shadow),
	OT_TEST_CASE(test_ground_is_shadowed_when_half_the_rays_are_blocked),
	OT_TEST_CASE(test_moving_the_anchor_moves_the_same_image),
	OT_TEST_CASE(test_geometry_far_toward_the_camera_renders),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
