#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

enum {
	DIRECTIONS = 2,
	CELL_WIDTH = 64,
	CELL_HEIGHT = 52,
	ANCHOR_X = 28,
	ANCHOR_Y = 34,
	STRIP_WIDTH = DIRECTIONS * CELL_WIDTH,
	STRIP_PIXELS = STRIP_WIDTH * CELL_HEIGHT,
	PATH_SIZE = 1024,
	FLAG_ARG = 1,
	DIR_ARG = 2,
	WRITE_ARGC = 3,
	USAGE_EXIT = 2,
	MAX_SHEET_FRAMES = 2,
};

static const char k_write_flag[] = "--write";
static const char k_check_flag[] = "--check";
static const char *const k_goldens[] = { "box", "cylinder", "ellipsoid", "wedge", "weathered" };
static const int32_t k_directions[DIRECTIONS] = { 0, 5 };

typedef struct golden_sheet {
	const char *name;
	int32_t frame_count;
	const char *frame_models[MAX_SHEET_FRAMES];
} golden_sheet;

static const golden_sheet k_sheet = {
	.name = "sheet",
	.frame_count = MAX_SHEET_FRAMES,
	.frame_models = { "sheet.00", "sheet.01" },
};
static const golden_sheet k_tile = {
	.name = "tile",
	.frame_count = 1,
	.frame_models = { "tile.00" },
};

typedef struct strip {
	uint8_t color[STRIP_PIXELS];
	uint8_t shadow[STRIP_PIXELS];
} strip;

/* The golden sheet's frames, the text their names point into, and its layout
 * and images. */
typedef struct sheet_render {
	const golden_sheet *golden;
	void *text[MAX_SHEET_FRAMES];
	tracer_model frames[MAX_SHEET_FRAMES];
	tracer_ramps ramps[MAX_SHEET_FRAMES];
	tracer_sheet sheet;
	int32_t width;
	int32_t height;
	uint8_t *color;
	uint8_t *shadow;
} sheet_render;

typedef struct image_size {
	int32_t width;
	int32_t height;
} image_size;

typedef int (*golden_step)(const char *dir, const char *name, const core_palette *palette);
typedef int (*palette_step)(const char *dir, const core_palette *palette);

static int load_palette(core_palette *palette, void **text)
{
	size_t size = 0;
	*text = SDL_LoadFile(OT_PALETTE_PATH, &size);
	OT_EXPECT(*text != NULL);
	int32_t line = 0;
	OT_EXPECT_EQ_I64(core_palette_load(*text, (int32_t)size, palette, &line), OT_OK);
	return 0;
}

static int each_golden(const char *dir, golden_step step, const core_palette *palette)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_goldens); i++) {
		OT_EXPECT_EQ_I64(step(dir, k_goldens[i], palette), 0);
	}
	return 0;
}

/* The palette's ramp names are views into its text, so the text outlives every step. */
static int with_palette(const char *dir, palette_step step)
{
	core_palette palette;
	void *text = NULL;
	int result = load_palette(&palette, &text);
	if (result == 0) {
		result = step(dir, &palette);
	}
	SDL_free(text);
	return result;
}

static int path_of(char *path, const char *dir, const char *name, const char *suffix)
{
	const int written = snprintf(path, PATH_SIZE, "%s/%s%s", dir, name, suffix);
	OT_EXPECT(written > 0 && written < PATH_SIZE);
	return 0;
}

static int render_model(const char *text, size_t size, const core_palette *palette, uint8_t *color, uint8_t *shadow)
{
	tracer_model model;
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(text, (int32_t)size, &model, &line), OT_OK);
	tracer_ramps ramps;
	core_str unknown_ramp;
	OT_EXPECT_EQ_I64(tracer_ramps_init(&model, palette, &ramps, &unknown_ramp), OT_OK);
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (int32_t d = 0; d < DIRECTIONS; d++) {
		const tracer_cell cell = {
			.width = CELL_WIDTH,
			.height = CELL_HEIGHT,
			.stride = STRIP_WIDTH,
			.anchor_x = ANCHOR_X,
			.anchor_y = ANCHOR_Y,
			.color = color + ((ptrdiff_t)d * CELL_WIDTH),
			.shadow = shadow + ((ptrdiff_t)d * CELL_WIDTH),
		};
		tracer_render(&model, &ramps, &cameras[k_directions[d]], &cell);
	}
	return 0;
}

static int render_golden(const char *name, const core_palette *palette, uint8_t *color, uint8_t *shadow)
{
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, OT_GOLDEN_DIR, name, ".model"), 0);
	size_t size = 0;
	char *text = SDL_LoadFile(path, &size);
	OT_EXPECT(text != NULL);
	const int result = render_model(text, size, palette, color, shadow);
	SDL_free(text);
	return result;
}

static uint8_t golden_index(const SDL_Surface *png, int32_t x, int32_t y)
{
	const uint8_t *rows = png->pixels;
	return rows[((ptrdiff_t)y * png->pitch) + x];
}

static int32_t count_differences(const SDL_Surface *png, const char *path, const uint8_t *pixels)
{
	int32_t differences = 0;
	for (int32_t y = 0; y < png->h; y++) {
		for (int32_t x = 0; x < png->w; x++) {
			const uint8_t golden = golden_index(png, x, y);
			const uint8_t rendered = pixels[(y * png->w) + x];
			if (golden != rendered && differences == 0) {
				(void)fprintf(stderr, "%s: first difference at (%d, %d), golden %d, rendered %d\n", path, (int)x,
					(int)y, (int)golden, (int)rendered);
			}
			differences += golden != rendered ? 1 : 0;
		}
	}
	return differences;
}

static int check_surface(const SDL_Surface *png, const char *path, image_size expected, const uint8_t *pixels)
{
	OT_EXPECT_EQ_I64(png->format, SDL_PIXELFORMAT_INDEX8);
	OT_EXPECT(png->w == expected.width && png->h == expected.height);
	OT_EXPECT_EQ_I64(count_differences(png, path, pixels), 0);
	return 0;
}

static int check_png(const char *dir, const char *name, const char *suffix, image_size expected, const uint8_t *pixels)
{
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, dir, name, suffix), 0);
	SDL_Surface *png = SDL_LoadPNG(path);
	OT_EXPECT(png != NULL);
	const int result = check_surface(png, path, expected, pixels);
	SDL_DestroySurface(png);
	return result;
}

static const image_size k_strip = { STRIP_WIDTH, CELL_HEIGHT };

static int check_golden(const char *dir, const char *name, const core_palette *palette)
{
	strip rendered;
	OT_EXPECT_EQ_I64(render_golden(name, palette, rendered.color, rendered.shadow), 0);
	OT_EXPECT_EQ_I64(check_png(dir, name, ".png", k_strip, rendered.color), 0);
	OT_EXPECT_EQ_I64(check_png(dir, name, ".shadow.png", k_strip, rendered.shadow), 0);
	return 0;
}

static int check_goldens(const char *dir, const core_palette *palette)
{
	return each_golden(dir, check_golden, palette);
}

static int test_renders_match_the_golden_images_exactly(void)
{
	return with_palette(OT_GOLDEN_DIR, check_goldens);
}

static int load_frame(sheet_render *r, int32_t f, const core_palette *palette)
{
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, OT_GOLDEN_DIR, r->golden->frame_models[f], ".model"), 0);
	size_t text_size = 0;
	r->text[f] = SDL_LoadFile(path, &text_size);
	OT_EXPECT(r->text[f] != NULL);
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(r->text[f], (int32_t)text_size, &r->frames[f], &line), OT_OK);
	core_str unknown_ramp;
	OT_EXPECT_EQ_I64(tracer_ramps_init(&r->frames[f], palette, &r->ramps[f], &unknown_ramp), OT_OK);
	return 0;
}

static int render_sheet(sheet_render *r, const core_palette *palette)
{
	for (int32_t f = 0; f < r->golden->frame_count; f++) {
		OT_EXPECT_EQ_I64(load_frame(r, f, palette), 0);
	}
	int32_t bad_frame = 0;
	OT_EXPECT_EQ_I64(tracer_sheet_layout(r->frames, r->golden->frame_count, &r->sheet, &bad_frame), OT_OK);
	r->width = r->sheet.directions * r->sheet.cell_width;
	r->height = r->golden->frame_count * r->sheet.cell_height;
	r->color = SDL_malloc((size_t)r->width * (size_t)r->height);
	r->shadow = SDL_malloc((size_t)r->width * (size_t)r->height);
	OT_EXPECT(r->color != NULL && r->shadow != NULL);
	tracer_sheet_render(&r->sheet, r->frames, r->ramps, r->color, r->shadow);
	return 0;
}

static void free_sheet(sheet_render *r)
{
	for (int32_t f = 0; f < r->golden->frame_count; f++) {
		SDL_free(r->text[f]);
	}
	SDL_free(r->color);
	SDL_free(r->shadow);
}

static int check_same_file(const char *path, const char *golden_path)
{
	size_t size = 0;
	size_t golden_size = 0;
	void *text = SDL_LoadFile(path, &size);
	void *golden = SDL_LoadFile(golden_path, &golden_size);
	const bool same = (bool)(text != NULL && golden != NULL && size == golden_size && memcmp(text, golden, size) == 0);
	SDL_free(text);
	SDL_free(golden);
	if (!same) {
		(void)fprintf(stderr, "%s differs from %s\n", path, golden_path);
	}
	return same ? 0 : 1;
}

/* Each check saves its own copy, so checks that ctest runs at once don't share a file. */
static int check_sheet_file(const char *dir, const char *saved_name, const sheet_render *r)
{
	char path[PATH_SIZE];
	char golden_path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, OT_OUT_DIR, saved_name, ".sheet"), 0);
	OT_EXPECT_EQ_I64(path_of(golden_path, dir, r->golden->name, ".sheet"), 0);
	OT_EXPECT_EQ_I64(tracer_sheet_save(path, &r->sheet, &r->frames[0]), OT_OK);
	return check_same_file(path, golden_path);
}

static int check_rendered_sheet(const char *dir, const char *saved_name, const sheet_render *r)
{
	const image_size images = { r->width, r->height };
	OT_EXPECT_EQ_I64(check_png(dir, r->golden->name, ".png", images, r->color), 0);
	OT_EXPECT_EQ_I64(check_png(dir, r->golden->name, ".shadow.png", images, r->shadow), 0);
	return check_sheet_file(dir, saved_name, r);
}

static int check_sheet(const char *dir, const char *saved_name, const golden_sheet *golden, const core_palette *palette)
{
	sheet_render r = { .golden = golden };
	int result = render_sheet(&r, palette);
	if (result == 0) {
		result = check_rendered_sheet(dir, saved_name, &r);
	}
	free_sheet(&r);
	return result;
}

static int check_golden_sheet(const char *dir, const core_palette *palette)
{
	return check_sheet(dir, "golden_sheet", &k_sheet, palette);
}

static int check_golden_tile(const char *dir, const core_palette *palette)
{
	return check_sheet(dir, "golden_tile", &k_tile, palette);
}

static int check_written_sheet(const char *dir, const core_palette *palette)
{
	return check_sheet(dir, "written_sheet", &k_sheet, palette);
}

static int test_a_sheet_matches_the_golden_sheet_exactly(void)
{
	return with_palette(OT_GOLDEN_DIR, check_golden_sheet);
}

static int test_a_one_direction_tile_without_outline_in_lower_light_matches_its_golden_exactly(void)
{
	return with_palette(OT_GOLDEN_DIR, check_golden_tile);
}

static int write_png(const char *dir, const char *name, const char *suffix, const core_palette *palette,
	image_size image, const uint8_t *pixels)
{
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, dir, name, suffix), 0);
	OT_EXPECT_EQ_I64(tracer_png_save(path, palette, image.width, image.height, pixels), OT_OK);
	return 0;
}

static int write_golden(const char *dir, const char *name, const core_palette *palette)
{
	strip rendered;
	OT_EXPECT_EQ_I64(render_golden(name, palette, rendered.color, rendered.shadow), 0);
	OT_EXPECT_EQ_I64(write_png(dir, name, ".png", palette, k_strip, rendered.color), 0);
	OT_EXPECT_EQ_I64(write_png(dir, name, ".shadow.png", palette, k_strip, rendered.shadow), 0);
	return 0;
}

static int write_rendered_sheet(const char *dir, const core_palette *palette, const sheet_render *r)
{
	const image_size images = { r->width, r->height };
	OT_EXPECT_EQ_I64(write_png(dir, r->golden->name, ".png", palette, images, r->color), 0);
	OT_EXPECT_EQ_I64(write_png(dir, r->golden->name, ".shadow.png", palette, images, r->shadow), 0);
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, dir, r->golden->name, ".sheet"), 0);
	OT_EXPECT_EQ_I64(tracer_sheet_save(path, &r->sheet, &r->frames[0]), OT_OK);
	return 0;
}

static int write_sheet(const char *dir, const golden_sheet *golden, const core_palette *palette)
{
	sheet_render r = { .golden = golden };
	int result = render_sheet(&r, palette);
	if (result == 0) {
		result = write_rendered_sheet(dir, palette, &r);
	}
	free_sheet(&r);
	return result;
}

static int write_goldens(const char *dir, const core_palette *palette)
{
	OT_EXPECT_EQ_I64(each_golden(dir, write_golden, palette), 0);
	OT_EXPECT_EQ_I64(write_sheet(dir, &k_sheet, palette), 0);
	return write_sheet(dir, &k_tile, palette);
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_renders_match_the_golden_images_exactly),
	OT_TEST_CASE(test_a_sheet_matches_the_golden_sheet_exactly),
	OT_TEST_CASE(test_a_one_direction_tile_without_outline_in_lower_light_matches_its_golden_exactly),
};

int main(int argc, char **argv)
{
	if (argc == WRITE_ARGC && strcmp(argv[FLAG_ARG], k_write_flag) == 0) {
		return with_palette(argv[DIR_ARG], write_goldens);
	}
	if (argc == WRITE_ARGC && strcmp(argv[FLAG_ARG], k_check_flag) == 0) {
		return with_palette(argv[DIR_ARG], check_written_sheet);
	}
	if (argc != 1) {
		(void)fprintf(stderr, "usage: %s [%s DIR | %s DIR]\n", argv[0], k_write_flag, k_check_flag);
		return USAGE_EXIT;
	}
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
