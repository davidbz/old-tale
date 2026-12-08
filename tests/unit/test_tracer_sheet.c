#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEAD(ground) "[model]\nversion = 1\nground = " ground "\n"
#define PAINT "[material paint]\nramp = olive\npattern = solid\nseed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\n"
#define PART(name, shape, size, x, y, z) \
	"[part " name "]\nshape = " shape "\nsize = " size "\ntransform = 1 0 0 " x " 0 1 0 " y " 0 0 1 " z \
	"\nmaterial = paint\n"
#define POINT(name, kind, at) "[point " name "]\nkind = " kind "\nat = " at "\n"
#define HULL PAINT PART("hull", "box", "4 2 1", "0", "0", "0.5")
#define MOUNT POINT("turret_mount", "mount", "0 0 1")
#define EXHAUST POINT("exhaust", "smoke", "-2 0 1")

enum {
	PAINT_RAMP = 2,
	GREY_RAMP = 3,
	MARGIN = 4,
	CANVAS_SIDE = 160,
	CANVAS_PIXELS = CANVAS_SIDE * CANVAS_SIDE,
	SLACK_PX = 8,
	FRAMES = 3,
	LAST_FRAME = FRAMES - 1,
	GROWING_FRAMES = 2,
	UNTOUCHED = -7,
};

/* The painted pixels' bounds in cell pixels, from the cell's top-left corner. */
typedef struct extent {
	int32_t left;
	int32_t top;
	int32_t right;
	int32_t bottom;
} extent;

typedef struct image {
	uint8_t color[CANVAS_PIXELS];
	uint8_t shadow[CANVAS_PIXELS];
} image;

typedef struct frames_case {
	const char *name;
	const char *last_frame;
	ot_err err;
} frames_case;

static const tracer_ramps k_ramps = { .material = { PAINT_RAMP }, .pattern = { PAINT_RAMP }, .grey = GREY_RAMP };

/* A tall pole with a long shadow, a turret whose ground lies below its
 * origin, and a ball beside an origin that it doesn't cover. */
static const char *const k_shapes[] = {
	HEAD("0") PAINT PART("pole", "box", "0.2 0.2 3", "0", "0", "1.5"),
	HEAD("-1.2") PAINT PART("turret", "cylinder", "1.6 1.6 0.6", "0.3", "0", "0.3")
		PART("barrel", "box", "1.8 0.15 0.15", "1.4", "0", "0.35"),
	HEAD("0") PAINT PART("ball", "ellipsoid", "1 1 1", "3", "2", "0.5"),
};

static const frames_case k_frames[] = {
	{ "the same points in another order", HEAD("0") HULL EXHAUST MOUNT, OT_OK },
	{ "the points moved", HEAD("0") HULL POINT("turret_mount", "mount", "0.1 0 1") EXHAUST, OT_OK },
	{ "another ground", HEAD("-1") HULL MOUNT EXHAUST, OT_ERR_SHEET_GROUND },
	{ "another kind", HEAD("0") HULL MOUNT POINT("exhaust", "fire", "-2 0 1"), OT_ERR_SHEET_POINTS },
	{ "another name", HEAD("0") HULL MOUNT POINT("muffler", "smoke", "-2 0 1"), OT_ERR_SHEET_POINTS },
	{ "a point fewer", HEAD("0") HULL MOUNT, OT_ERR_SHEET_POINTS },
	{ "a point more", HEAD("0") HULL MOUNT EXHAUST POINT("fire", "fire", "0 0 1"), OT_ERR_SHEET_POINTS },
};

static int load(const char *text, tracer_model *out)
{
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(text, (int32_t)strlen(text), out, &line), OT_OK);
	return 0;
}

static extent grown(extent e, int32_t x, int32_t y)
{
	return (extent){
		.left = x < e.left ? x : e.left,
		.top = y < e.top ? y : e.top,
		.right = x > e.right ? x : e.right,
		.bottom = y > e.bottom ? y : e.bottom,
	};
}

static int paint(const tracer_model *model, const tracer_sheet *sheet, const tracer_camera *camera, extent *painted)
{
	const int32_t width = sheet->cell_width + (2 * MARGIN);
	const int32_t height = sheet->cell_height + (2 * MARGIN);
	OT_EXPECT(width <= CANVAS_SIDE && height <= CANVAS_SIDE);
	image canvas;
	const tracer_cell cell = {
		.width = width,
		.height = height,
		.stride = width,
		.anchor_x = sheet->anchor_x + MARGIN,
		.anchor_y = sheet->anchor_y + MARGIN,
		.color = canvas.color,
		.shadow = canvas.shadow,
	};
	tracer_render(model, &k_ramps, camera, &cell);
	for (int32_t y = 0; y < height; y++) {
		for (int32_t x = 0; x < width; x++) {
			const int32_t at = (y * width) + x;
			if (canvas.color[at] != TRACER_TRANSPARENT || canvas.shadow[at] != TRACER_TRANSPARENT) {
				*painted = grown(*painted, x - MARGIN, y - MARGIN);
			}
		}
	}
	return 0;
}

static int paint_every_direction(const tracer_model *model, const tracer_sheet *sheet, extent *painted)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		OT_EXPECT_EQ_I64(paint(model, sheet, &cameras[d], painted), 0);
	}
	return 0;
}

static int check_inside(const tracer_sheet *sheet, extent painted)
{
	OT_EXPECT(painted.left >= 0 && painted.top >= 0);
	OT_EXPECT(painted.right < sheet->cell_width && painted.bottom < sheet->cell_height);
	return 0;
}

static int check_tight(const tracer_sheet *sheet, extent painted)
{
	OT_EXPECT(painted.left <= SLACK_PX && painted.top <= SLACK_PX);
	OT_EXPECT(painted.right >= sheet->cell_width - 1 - SLACK_PX);
	OT_EXPECT(painted.bottom >= sheet->cell_height - 1 - SLACK_PX);
	return 0;
}

static int check_cell_fits(const char *text)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(text, &model), 0);
	tracer_sheet sheet;
	int32_t bad_frame = UNTOUCHED;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(&model, 1, &sheet, &bad_frame), OT_OK);
	extent painted = {
		.left = sheet.anchor_x,
		.top = sheet.anchor_y,
		.right = sheet.anchor_x,
		.bottom = sheet.anchor_y,
	};
	OT_EXPECT_EQ_I64(paint_every_direction(&model, &sheet, &painted), 0);
	OT_EXPECT_EQ_I64(check_inside(&sheet, painted), 0);
	return check_tight(&sheet, painted);
}

/* The cell holds the corners of each part's bounding box, which stand off a
 * round part, and the shadows that any one of the 16 rays casts, which reach
 * past the half-blocked edge, so it may have a few pixels to spare. */
static int test_the_cell_holds_every_painted_pixel_and_little_more(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_shapes); i++) {
		if (check_cell_fits(k_shapes[i]) != 0) {
			(void)fprintf(stderr, "shape %zu\n", i);
			return 1;
		}
	}
	return 0;
}

static int load_frames(const char *last_frame, tracer_model frames[FRAMES])
{
	for (int32_t f = 0; f < LAST_FRAME; f++) {
		OT_EXPECT_EQ_I64(load(HEAD("0") HULL MOUNT EXHAUST, &frames[f]), 0);
	}
	OT_EXPECT_EQ_I64(load(last_frame, &frames[LAST_FRAME]), 0);
	return 0;
}

static int check_layout(const tracer_model frames[FRAMES], ot_err expected)
{
	tracer_sheet sheet = { .frame_count = UNTOUCHED };
	int32_t bad_frame = UNTOUCHED;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(frames, FRAMES, &sheet, &bad_frame), expected);
	const bool laid_out = (bool)(expected == OT_OK);
	OT_EXPECT_EQ_I64(sheet.frame_count, laid_out ? FRAMES : UNTOUCHED);
	OT_EXPECT_EQ_I64(bad_frame, laid_out ? UNTOUCHED : LAST_FRAME);
	return 0;
}

static int check_frames(const frames_case *c)
{
	tracer_model frames[FRAMES];
	OT_EXPECT_EQ_I64(load_frames(c->last_frame, frames), 0);
	return check_layout(frames, c->err);
}

static int test_every_frame_has_the_first_frames_ground_and_points(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_frames); i++) {
		if (check_frames(&k_frames[i]) != 0) {
			(void)fprintf(stderr, "frames: %s\n", k_frames[i].name);
			return 1;
		}
	}
	return 0;
}

/* The second frame reaches farther than the first. */
static int test_the_cell_holds_the_largest_frame(void)
{
	tracer_model frames[GROWING_FRAMES];
	OT_EXPECT_EQ_I64(load(HEAD("0") PAINT PART("short", "box", "1 1 1", "0", "0", "0.5"), &frames[0]), 0);
	OT_EXPECT_EQ_I64(load(HEAD("0") PAINT PART("long", "box", "5 1 1", "1", "0", "0.5"), &frames[1]), 0);
	tracer_sheet sheet;
	int32_t bad_frame = UNTOUCHED;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(frames, GROWING_FRAMES, &sheet, &bad_frame), OT_OK);
	extent painted = {
		.left = sheet.anchor_x,
		.top = sheet.anchor_y,
		.right = sheet.anchor_x,
		.bottom = sheet.anchor_y,
	};
	OT_EXPECT_EQ_I64(paint_every_direction(&frames[1], &sheet, &painted), 0);
	return check_inside(&sheet, painted);
}

static int test_a_cell_past_the_limit_is_rejected(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD("0") PAINT PART("far", "box", "1 1 1", "100", "0", "0.5"), &model), 0);
	tracer_sheet sheet = { .frame_count = UNTOUCHED };
	int32_t bad_frame = UNTOUCHED;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(&model, 1, &sheet, &bad_frame), OT_ERR_SHEET_TOO_LARGE);
	OT_EXPECT_EQ_I64(sheet.frame_count, UNTOUCHED);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_the_cell_holds_every_painted_pixel_and_little_more),
	OT_TEST_CASE(test_every_frame_has_the_first_frames_ground_and_points),
	OT_TEST_CASE(test_the_cell_holds_the_largest_frame),
	OT_TEST_CASE(test_a_cell_past_the_limit_is_rejected),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
