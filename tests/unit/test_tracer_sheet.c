#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEAD(ground) "[model]\nversion = 1\nground = " ground "\n"
#define PAINT \
	"[material paint]\nramp = olive\npattern = solid\nseed = 1\n" \
	"mud = 0\ndust = 0\nrust = 0\nscorch = 0\nsoot = 0\n"
#define PART(name, shape, size, x, y, z) \
	"[part " name "]\nshape = " shape "\nsize = " size "\ntransform = 1 0 0 " x " 0 1 0 " y " 0 0 1 " z \
	"\nmaterial = paint\n"
#define POINT(name, kind, at) "[point " name "]\nkind = " kind "\nat = " at "\n"
#define HULL PAINT PART("hull", "box", "4 2 1", "0", "0", "0.5")
#define MOUNT POINT("turret_mount", "mount", "0 0 1")
#define EXHAUST POINT("exhaust", "smoke", "-2 0 1")
#define CUBE(z) HEAD("0") PAINT PART("cube", "box", "0.5 0.5 0.5", "0", "0", z)
#define ONE_DIRECTION "directions = 1\n"
#define ONE_DIRECTION_CUBE(z) HEAD("0") ONE_DIRECTION PAINT PART("cube", "box", "0.5 0.5 0.5", "0", "0", z)
/* A bar 10 m long: 82 px wide when it faces north, and 113 px when it faces
 * north-east, across the screen. */
#define ONE_DIRECTION_BAR HEAD("0") ONE_DIRECTION PAINT PART("bar", "box", "10 0.2 0.2", "0", "0", "0.1")

enum {
	PAINT_RAMP = 2,
	GREY_RAMP = 3,
	OTHER_RAMP = 1,
	MARGIN = 4,
	CANVAS_SIDE = 160,
	CANVAS_PIXELS = CANVAS_SIDE * CANVAS_SIDE,
	SHEET_FRAMES = 2,
	SHEET_PIXELS = 64 * 1024,
	SLACK_PX = 8,
	FRAMES = 3,
	LAST_FRAME = FRAMES - 1,
	GROWING_FRAMES = 2,
	UNTOUCHED = -7,
	HEIGHT_PX_PER_M = -10,
	CELL_WIDTH = 40,
	CELL_HEIGHT = 30,
	ANCHOR_X = 20,
	ANCHOR_Y = 25,
	TEXT_CAPACITY = 4096,
	PATH_CAPACITY = 1024,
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
static const tracer_ramps k_frame_ramps[SHEET_FRAMES] = {
	{ .material = { PAINT_RAMP }, .pattern = { PAINT_RAMP }, .grey = GREY_RAMP },
	{ .material = { OTHER_RAMP }, .pattern = { OTHER_RAMP }, .grey = GREY_RAMP },
};
/* A point 2 m ahead is 16 px across and 8 px into the screen when the model
 * faces north, east, south, or west. */
static const char *const k_ahead_offsets[] = {
	"\nd00 = 16 -8\n",
	"\nd08 = 16 8\n",
	"\nd16 = -16 8\n",
	"\nd24 = -16 -8\n",
};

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
	{ "another direction count", HEAD("0") ONE_DIRECTION HULL MOUNT EXHAUST, OT_ERR_SHEET_DIRECTIONS },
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
			if (canvas.color[at] != CORE_PALETTE_TRANSPARENT || canvas.shadow[at] != CORE_PALETTE_TRANSPARENT) {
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
	for (int32_t d = 0; d < sheet->directions; d++) {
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

static int test_every_frame_has_the_first_frames_ground_directions_and_points(void)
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

static int test_a_one_direction_cell_holds_direction_0_and_little_more(void)
{
	OT_EXPECT_EQ_I64(check_cell_fits(ONE_DIRECTION_BAR), 0);
	tracer_model model;
	OT_EXPECT_EQ_I64(load(ONE_DIRECTION_BAR, &model), 0);
	tracer_sheet sheet;
	int32_t bad_frame = UNTOUCHED;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(&model, 1, &sheet, &bad_frame), OT_OK);
	OT_EXPECT_EQ_I64(sheet.directions, 1);
	return 0;
}

typedef struct sheet_images {
	uint8_t color[SHEET_PIXELS];
	uint8_t shadow[SHEET_PIXELS];
} sheet_images;

static bool same_cell(const tracer_sheet *sheet, const sheet_images *images, const image *cell, int32_t f, int32_t d)
{
	const int32_t stride = sheet->directions * sheet->cell_width;
	const int32_t corner = (f * sheet->cell_height * stride) + (d * sheet->cell_width);
	for (int32_t y = 0; y < sheet->cell_height; y++) {
		const int32_t row = corner + (y * stride);
		const int32_t cell_row = y * sheet->cell_width;
		if (memcmp(images->color + row, cell->color + cell_row, (size_t)sheet->cell_width) != 0 ||
			memcmp(images->shadow + row, cell->shadow + cell_row, (size_t)sheet->cell_width) != 0) {
			return false;
		}
	}
	return true;
}

static void render_cell(const tracer_model *frame, const tracer_ramps *ramps, const tracer_sheet *sheet,
	const tracer_camera *camera, uint8_t *color, uint8_t *shadow)
{
	const tracer_cell cell = {
		.width = sheet->cell_width,
		.height = sheet->cell_height,
		.stride = sheet->cell_width,
		.anchor_x = sheet->anchor_x,
		.anchor_y = sheet->anchor_y,
		.color = color,
		.shadow = shadow,
	};
	tracer_render(frame, ramps, camera, &cell);
}

static int check_cells(const tracer_sheet *sheet, const tracer_model *frames, const sheet_images *images)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (int32_t f = 0; f < SHEET_FRAMES; f++) {
		for (int32_t d = 0; d < sheet->directions; d++) {
			image alone;
			render_cell(&frames[f], &k_frame_ramps[f], sheet, &cameras[d], alone.color, alone.shadow);
			OT_EXPECT(same_cell(sheet, images, &alone, f, d));
		}
	}
	return 0;
}

static int check_rendered_sheet(const char *first_frame, const char *second_frame)
{
	tracer_model frames[SHEET_FRAMES];
	OT_EXPECT_EQ_I64(load(first_frame, &frames[0]), 0);
	OT_EXPECT_EQ_I64(load(second_frame, &frames[1]), 0);
	tracer_sheet sheet;
	int32_t bad_frame = UNTOUCHED;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(frames, SHEET_FRAMES, &sheet, &bad_frame), OT_OK);
	OT_EXPECT(sheet.cell_width * sheet.cell_height <= CANVAS_PIXELS);
	OT_EXPECT(sheet.directions * sheet.cell_width * SHEET_FRAMES * sheet.cell_height <= SHEET_PIXELS);
	sheet_images images;
	tracer_sheet_render(&sheet, frames, k_frame_ramps, images.color, images.shadow);
	return check_cells(&sheet, frames, &images);
}

static int test_frame_f_in_direction_d_fills_row_f_and_column_d(void)
{
	return check_rendered_sheet(CUBE("0.25"), CUBE("0.75"));
}

static int test_a_one_direction_sheet_is_one_column_of_frames(void)
{
	return check_rendered_sheet(ONE_DIRECTION_CUBE("0.25"), ONE_DIRECTION_CUBE("0.75"));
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

static int append(char *text, size_t *len, const char *line)
{
	const int written = snprintf(text + *len, TEXT_CAPACITY - *len, "%s", line);
	OT_EXPECT(written > 0 && (size_t)written < TEXT_CAPACITY - *len);
	*len += (size_t)written;
	return 0;
}

static int append_point(char *text, size_t *len, const char *section, int32_t directions, int32_t dy)
{
	OT_EXPECT_EQ_I64(append(text, len, section), 0);
	char line[TEXT_CAPACITY];
	for (int32_t d = 0; d < directions; d++) {
		(void)snprintf(line, sizeof line, "d%02d = 0 %d\n", (int)d, (int)dy);
		OT_EXPECT_EQ_I64(append(text, len, line), 0);
	}
	return 0;
}

/* A point on the origin sits on the anchor, and one 1 m above it 4√6 ≈ 9.8 px
 * higher, in every direction. */
static int expected_text(char *text, int32_t directions)
{
	size_t len = 0;
	char header[TEXT_CAPACITY];
	(void)snprintf(header, sizeof header,
		"[sheet]\nversion = 1\ndirections = %d\nframes = %d\ncell = %d %d\nanchor = %d %d\n", (int)directions, FRAMES,
		CELL_WIDTH, CELL_HEIGHT, ANCHOR_X, ANCHOR_Y);
	OT_EXPECT_EQ_I64(append(text, &len, header), 0);
	OT_EXPECT_EQ_I64(append_point(text, &len, "\n[point origin]\nkind = mount\n", directions, 0), 0);
	OT_EXPECT_EQ_I64(append_point(text, &len, "\n[point above]\nkind = smoke\n", directions, HEIGHT_PX_PER_M), 0);
	return 0;
}

static int check_file(const char *path, const char *expected)
{
	size_t size = 0;
	char *saved = SDL_LoadFile(path, &size);
	OT_EXPECT(saved != NULL);
	const bool same = (bool)(size == strlen(expected) && memcmp(saved, expected, size) == 0);
	SDL_free(saved);
	OT_EXPECT(same);
	return 0;
}

static int check_sheet_file(int32_t directions)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(
		load(HEAD("0") HULL POINT("origin", "mount", "0 0 0") POINT("above", "smoke", "0 0 1"), &model), 0);
	const tracer_sheet sheet = {
		.directions = directions,
		.frame_count = FRAMES,
		.cell_width = CELL_WIDTH,
		.cell_height = CELL_HEIGHT,
		.anchor_x = ANCHOR_X,
		.anchor_y = ANCHOR_Y,
	};
	char path[PATH_CAPACITY];
	(void)snprintf(path, sizeof path, "%s/test_tracer_sheet.sheet", OT_OUT_DIR);
	OT_EXPECT_EQ_I64(tracer_sheet_save(path, &sheet, &model), OT_OK);
	char expected[TEXT_CAPACITY];
	OT_EXPECT_EQ_I64(expected_text(expected, directions), 0);
	return check_file(path, expected);
}

static int test_the_sheet_file_lists_the_grid_and_each_points_offsets(void)
{
	return check_sheet_file(TRACER_DIRECTIONS);
}

static int test_a_one_direction_sheet_file_lists_direction_0_alone(void)
{
	return check_sheet_file(1);
}

static int check_lines(const char *path)
{
	char *saved = SDL_LoadFile(path, NULL);
	OT_EXPECT(saved != NULL);
	bool found = true;
	for (size_t i = 0; i < OT_TEST_COUNT(k_ahead_offsets); i++) {
		found = (bool)(found && strstr(saved, k_ahead_offsets[i]) != NULL);
	}
	SDL_free(saved);
	OT_EXPECT(found);
	return 0;
}

static int test_a_point_ahead_turns_with_the_direction(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD("0") HULL POINT("ahead", "muzzle", "2 0 0"), &model), 0);
	const tracer_sheet sheet = { .directions = TRACER_DIRECTIONS, .frame_count = 1, .cell_width = 1, .cell_height = 1 };
	char path[PATH_CAPACITY];
	(void)snprintf(path, sizeof path, "%s/test_tracer_sheet_ahead.sheet", OT_OUT_DIR);
	OT_EXPECT_EQ_I64(tracer_sheet_save(path, &sheet, &model), OT_OK);
	return check_lines(path);
}

static int test_saving_into_a_missing_folder_fails(void)
{
	tracer_model model;
	OT_EXPECT_EQ_I64(load(HEAD("0") HULL MOUNT, &model), 0);
	const tracer_sheet sheet = { .directions = TRACER_DIRECTIONS, .frame_count = 1, .cell_width = 1, .cell_height = 1 };
	OT_EXPECT_EQ_I64(tracer_sheet_save(OT_OUT_DIR "/no_such_folder/x.sheet", &sheet, &model), OT_ERR_SHEET_SAVE);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_the_cell_holds_every_painted_pixel_and_little_more),
	OT_TEST_CASE(test_every_frame_has_the_first_frames_ground_directions_and_points),
	OT_TEST_CASE(test_the_cell_holds_the_largest_frame),
	OT_TEST_CASE(test_a_one_direction_cell_holds_direction_0_and_little_more),
	OT_TEST_CASE(test_frame_f_in_direction_d_fills_row_f_and_column_d),
	OT_TEST_CASE(test_a_one_direction_sheet_is_one_column_of_frames),
	OT_TEST_CASE(test_a_cell_past_the_limit_is_rejected),
	OT_TEST_CASE(test_the_sheet_file_lists_the_grid_and_each_points_offsets),
	OT_TEST_CASE(test_a_one_direction_sheet_file_lists_direction_0_alone),
	OT_TEST_CASE(test_a_point_ahead_turns_with_the_direction),
	OT_TEST_CASE(test_saving_into_a_missing_folder_fails),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
