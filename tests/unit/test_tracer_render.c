#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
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
#define BOX_WITHOUT_OUTLINE HEAD "outline = 0\n" MATERIALS PART("box", "box", "2 2 2", "0", "0", "1", "paint")
#define DIM_BOX HEAD "light_scale = 0.62\n" MATERIALS PART("box", "box", "2 2 2", "0", "0", "1", "paint")
#define TURNED_BOX(transform) \
	HEAD MATERIALS "[part box]\nshape = box\nsize = 3 3 2\ntransform = " transform "\nmaterial = paint\n"
#define SIDE_AT_4_495 TURNED_BOX("0.9216 0.3882 0 0 -0.3882 0.9216 0 0 0 0 1 1")
#define SIDE_AT_4_505 TURNED_BOX("0.9181 0.3964 0 0 -0.3964 0.9181 0 0 0 0 1 1")
#define TOP_TILTED_21_WEST TURNED_BOX("1 0 0 0 0 0.9336 0.3584 0 0 -0.3584 0.9336 1")
#define SLAB_TILTED_20_WEST \
	"[part slab]\nshape = box\nsize = 4 3 0.2\ntransform = 1 0 0 0 0 0.9397 0.342 0 0 -0.342 0.9397 0.6\n" \
	"material = paint\n"
#define WALL_ON_SLAB HEAD MATERIALS SLAB_TILTED_20_WEST PART("wall", "box", "4 0.2 2", "0", "1.2", "1.25", "paint")
#define SLAB_TILTED_30_WEST \
	"[part slab]\nshape = box\nsize = 4 3 0.2\ntransform = 1 0 0 0 0 0.866 0.5 0 0 -0.5 0.866 0.9\n" \
	"material = paint\n"
#define WALL_ON_STEEP_SLAB \
	HEAD MATERIALS SLAB_TILTED_30_WEST PART("wall", "box", "4 0.2 2", "0", "1.45", "1.9", "paint")
/* 2000 m toward the camera of direction 0 from the origin, 2 px below it on screen. */
#define FAR_BOX HEAD MATERIALS PART("box", "box", "2 2 2", "-1225", "-1225", "1000", "paint")

enum {
	PAINT_RAMP = 2,
	FIRE_RAMP = 5,
	GREY_RAMP = 3,
	GROUND_SHADOW = CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * GREY_RAMP),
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
	TOP_EDGE_X = -2,
	TOP_EDGE_ROW = -27,
	FAR_BOX_ROW = 2,
	NORTH = 0,
	OBLIQUE = 5,
	LIT_SHADE = 5,
	LIT_COLOR = CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * PAINT_RAMP) + LIT_SHADE,
	FLAME_COLOR = CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * FIRE_RAMP) + FLAME_SHADE,
	PICTURE_SIDE = 8,
	PICTURE_PIXELS = PICTURE_SIDE * PICTURE_SIDE,
};

/* Pictures for the outline: '.' is transparent, 'p' lit paint, 'f' a flame,
 * and '#' ink. */
typedef struct picture {
	const char *rows[PICTURE_SIDE];
} picture;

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

/* A shade is floor(sqrt(direct) × 7 + 0.5). A side gets half the sky, a
 * direct light of 0.65 × 0.5 = 0.325, so shade 3.99 rounds to 4, and the south
 * side turned to face a share f of the way west adds 0.35 f cos 50° of sun.
 * f = 0.3882 gives 4.495 and f = 0.3964 gives 4.505. The top gets the whole
 * sky and the sun 50° up, 0.65 + 0.35 sin 50° = 0.918, shade 6.71, and a top
 * tilted 21° west gets 6.86. The slab, tilted 20° west, gets 0.65 (1 +
 * cos 20°) / 2 = 0.630 of sky, shade 5.56, and with the sun 0.959, shade 6.86.
 * A light scale of 0.62 takes the top to √0.918 × 0.62 × 7 = 4.16 and the
 * south side to √0.325 × 0.62 × 7 = 2.47. */
static const window_case k_windows[] = {
	{ "top", BOX, -2, -21, 7 },
	{ "south side", BOX, -10, -8, 4 },
	{ "east side, away from the sun", BOX, 7, -8, 4 },
	{ "south side turned to 4.495", SIDE_AT_4_495, -20, -8, 4 },
	{ "south side turned to 4.505", SIDE_AT_4_505, -20, -8, 5 },
	{ "top tilted to 6.86", TOP_TILTED_21_WEST, -8, -23, 7 },
	{ "slab behind the wall", WALL_ON_SLAB, -4, -10, 6 },
	{ "slab in the sun", WALL_ON_SLAB, 8, -10, 7 },
	{ "top at 0.62 light", DIM_BOX, -2, -21, 4 },
	{ "south side at 0.62 light", DIM_BOX, -10, -8, 2 },
};

/* The ground around the box near its shadow's edge, named by how many of the
 * 16 shadow rays the box blocks. */
static const ground_case k_shadow_edge[] = {
	{ "14 of 16 blocked", NORTH, 20, 9, GROUND_SHADOW },
	{ "9 of 16 blocked", NORTH, 21, 10, GROUND_SHADOW },
	{ "8 of 16 blocked", OBLIQUE, 25, 5, GROUND_SHADOW },
	{ "7 of 16 blocked", NORTH, 21, 2, CORE_PALETTE_TRANSPARENT },
	{ "5 of 16 blocked", NORTH, 21, 11, CORE_PALETTE_TRANSPARENT },
	{ "2 of 16 blocked", NORTH, 22, 11, CORE_PALETTE_TRANSPARENT },
	{ "west of the box", NORTH, -20, -10, CORE_PALETTE_TRANSPARENT },
	{ "east of the box", NORTH, 12, 6, GROUND_SHADOW },
};

/* The slab tilted 30° west, where the wall hides part of the sun. It gets
 * 0.65 (1 + cos 30°) / 2 = 0.606 of sky, shade 5.45, and up to 0.35 cos 10° =
 * 0.345 of sun, shade 6.83. A hard shadow would show only shades 5 and 7 here.
 * From 5 to 15 blocked rays give shade 6. */
static const pixel_case k_penumbra[] = {
	{ "16 of 16 blocked", -2, -10, 5 },
	{ "5 of 16 blocked", 0, -10, 6 },
	{ "none blocked", 2, -10, 7 },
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
	return (uint8_t)(CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * ramp) + shade);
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
	OT_EXPECT(r.color[at(0, EDGE_ROW)] != CORE_PALETTE_TRANSPARENT);
	const char *seven_of_16 = HEAD MATERIALS PART("box", "box", "2 2 2", "2.08", "0", "1", "paint")
		PART("bead1", "ellipsoid", BEAD, "-1.3645", "-1.3801", "2.6386", "paint")
			PART("bead2", "ellipsoid", BEAD, "-1.3488", "-1.3957", "2.6386", "paint")
				PART("bead3", "ellipsoid", BEAD, "-1.3723", "-1.3879", "2.6195", "paint");
	OT_EXPECT_EQ_I64(render_model(seven_of_16, r.color, r.shadow), 0);
	OT_EXPECT_EQ_I64(r.color[at(0, EDGE_ROW)], CORE_PALETTE_TRANSPARENT);
	OT_EXPECT(r.color[at(1, EDGE_ROW)] != CORE_PALETTE_TRANSPARENT);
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
		OT_EXPECT(r.color[i] == CORE_PALETTE_TRANSPARENT || r.color[i] == color_of(FIRE_RAMP, FLAME_SHADE));
		opaque += r.color[i] == CORE_PALETTE_TRANSPARENT ? 0 : 1;
	}
	OT_EXPECT(opaque > 0);
	return 0;
}

static int test_a_part_casts_a_soft_shadow(void)
{
	render r;
	OT_EXPECT_EQ_I64(render_model(WALL_ON_STEEP_SLAB, r.color, r.shadow), 0);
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
	OT_EXPECT(r.color[at(0, FAR_BOX_ROW)] != CORE_PALETTE_TRANSPARENT);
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

static uint8_t picture_color(char pixel)
{
	switch (pixel) {
	case 'p':
		return LIT_COLOR;
	case 'f':
		return FLAME_COLOR;
	case '#':
		return GROUND_SHADOW;
	default:
		return CORE_PALETTE_TRANSPARENT;
	}
}

static tracer_cell picture_cell(const picture *p, uint8_t color[PICTURE_PIXELS])
{
	tracer_cell cell = { .stride = PICTURE_SIDE, .color = color };
	for (int32_t row = 0; row < PICTURE_SIDE && p->rows[row] != NULL; row++) {
		cell.height = row + 1;
		cell.width = (int32_t)strlen(p->rows[row]);
		for (int32_t col = 0; col < cell.width; col++) {
			color[(row * PICTURE_SIDE) + col] = picture_color(p->rows[row][col]);
		}
	}
	return cell;
}

static void outline_picture(const tracer_cell *cell)
{
	bool glowing[CORE_PALETTE_MAX_COLORS] = { false };
	glowing[FLAME_COLOR] = true;
	tracer_outline(cell, GROUND_SHADOW, glowing);
}

static bool outlines_to(const picture *before, const picture *after)
{
	uint8_t color[PICTURE_PIXELS] = { 0 };
	uint8_t expected[PICTURE_PIXELS] = { 0 };
	const tracer_cell cell = picture_cell(before, color);
	(void)picture_cell(after, expected);
	outline_picture(&cell);
	return (bool)(memcmp(color, expected, sizeof color) == 0);
}

static int test_the_silhouette_is_inked_and_the_inside_is_not(void)
{
	const picture block = { { ".......", ".ppppp.", ".ppppp.", ".ppppp.", ".ppppp.", ".ppppp.", "......." } };
	const picture inked = { { ".......", ".#####.", ".#ppp#.", ".#ppp#.", ".#ppp#.", ".#####.", "......." } };
	OT_EXPECT(outlines_to(&block, &inked));
	return 0;
}

static int test_pixels_past_the_cell_edge_count_as_transparent(void)
{
	const picture full = { { "ppppp", "ppppp", "ppppp", "ppppp" } };
	const picture inked = { { "#####", "#ppp#", "#ppp#", "#####" } };
	OT_EXPECT(outlines_to(&full, &inked));
	return 0;
}

static int test_a_one_pixel_part_keeps_its_light(void)
{
	const picture lines = { { "........", ".pppp.p.", "......p.", ".p....p.", "..p.....", "...p..p.", "........" } };
	OT_EXPECT(outlines_to(&lines, &lines));
	return 0;
}

static int test_a_two_pixel_part_keeps_its_near_side_lit(void)
{
	const picture across = { { ".......", ".ppppp.", ".ppppp.", "......." } };
	const picture across_inked = { { ".......", ".ppppp.", ".#####.", "......." } };
	const picture down = { { "....", ".pp.", ".pp.", ".pp.", ".pp.", ".pp.", "...." } };
	const picture down_inked = { { "....", ".p#.", ".p#.", ".p#.", ".p#.", ".p#.", "...." } };
	OT_EXPECT(outlines_to(&across, &across_inked));
	OT_EXPECT(outlines_to(&down, &down_inked));
	return 0;
}

static int test_a_three_pixel_part_is_inked_on_both_sides(void)
{
	const picture bar = { { ".......", ".ppppp.", ".ppppp.", ".ppppp.", "......." } };
	const picture inked = { { ".......", ".#####.", ".#ppp#.", ".#####.", "......." } };
	OT_EXPECT(outlines_to(&bar, &inked));
	return 0;
}

static int test_fire_is_never_inked(void)
{
	const picture burning = { { ".....", ".fpp.", ".ppp.", ".ppf.", "....." } };
	const picture inked = { { ".....", ".f##.", ".#p#.", ".##f.", "....." } };
	OT_EXPECT(outlines_to(&burning, &inked));
	return 0;
}

static int test_the_outline_reads_only_opacity(void)
{
	const picture shape = { { "........", ".pppp.p.", ".pppppp.", ".pp.ppp.", ".pppppp.", "..ppp...", "........" } };
	uint8_t once[PICTURE_PIXELS] = { 0 };
	uint8_t twice[PICTURE_PIXELS] = { 0 };
	const tracer_cell first = picture_cell(&shape, once);
	const tracer_cell second = picture_cell(&shape, twice);
	outline_picture(&first);
	outline_picture(&second);
	outline_picture(&second);
	OT_EXPECT(memcmp(once, twice, sizeof once) == 0);
	return 0;
}

static int test_a_rendered_model_is_outlined(void)
{
	render r;
	OT_EXPECT_EQ_I64(render_model(BOX, r.color, r.shadow), 0);
	OT_EXPECT_EQ_I64(r.color[at(TOP_EDGE_X, TOP_EDGE_ROW)], GROUND_SHADOW);
	OT_EXPECT(r.color[at(TOP_EDGE_X, TOP_EDGE_ROW + 1)] != GROUND_SHADOW);
	return 0;
}

static bool same_but_for_ink(const render *outlined, const render *plain, int32_t i)
{
	const uint8_t inked = outlined->color[i];
	const uint8_t bare = plain->color[i];
	const bool same_opacity = (bool)((inked == CORE_PALETTE_TRANSPARENT) == (bare == CORE_PALETTE_TRANSPARENT));
	return (bool)(same_opacity && bare != GROUND_SHADOW && (inked == bare || inked == GROUND_SHADOW));
}

static int check_differs_only_by_ink(const render *outlined, const render *plain)
{
	int32_t inked = 0;
	int32_t differing = 0;
	for (int32_t i = 0; i < CELL_PIXELS; i++) {
		differing += same_but_for_ink(outlined, plain, i) ? 0 : 1;
		inked += outlined->color[i] == GROUND_SHADOW ? 1 : 0;
	}
	OT_EXPECT_EQ_I64(differing, 0);
	OT_EXPECT(inked > 0);
	OT_EXPECT(memcmp(outlined->shadow, plain->shadow, sizeof plain->shadow) == 0);
	return 0;
}

static int test_a_model_without_its_outline_has_no_ink(void)
{
	render outlined;
	render plain;
	OT_EXPECT_EQ_I64(render_model(BOX, outlined.color, outlined.shadow), 0);
	OT_EXPECT_EQ_I64(render_model(BOX_WITHOUT_OUTLINE, plain.color, plain.shadow), 0);
	return check_differs_only_by_ink(&outlined, &plain);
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
	OT_TEST_CASE(test_the_silhouette_is_inked_and_the_inside_is_not),
	OT_TEST_CASE(test_pixels_past_the_cell_edge_count_as_transparent),
	OT_TEST_CASE(test_a_one_pixel_part_keeps_its_light),
	OT_TEST_CASE(test_a_two_pixel_part_keeps_its_near_side_lit),
	OT_TEST_CASE(test_a_three_pixel_part_is_inked_on_both_sides),
	OT_TEST_CASE(test_fire_is_never_inked),
	OT_TEST_CASE(test_the_outline_reads_only_opacity),
	OT_TEST_CASE(test_a_rendered_model_is_outlined),
	OT_TEST_CASE(test_a_model_without_its_outline_has_no_ink),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
