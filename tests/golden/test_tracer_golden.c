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
};

static const char k_write_flag[] = "--write";
static const char *const k_goldens[] = { "box", "cylinder", "ellipsoid", "wedge", "weathered" };
static const int32_t k_directions[DIRECTIONS] = { 0, 5 };

typedef struct strip {
	uint8_t color[STRIP_PIXELS];
	uint8_t shadow[STRIP_PIXELS];
} strip;

typedef int (*golden_step)(const char *dir, const char *name, const tracer_palette *palette);

static int load_palette(tracer_palette *palette, void **text)
{
	size_t size = 0;
	*text = SDL_LoadFile(OT_PALETTE_PATH, &size);
	OT_EXPECT(*text != NULL);
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_palette_load(*text, (int32_t)size, palette, &line), OT_OK);
	return 0;
}

static int each_golden(const char *dir, golden_step step, const tracer_palette *palette)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_goldens); i++) {
		OT_EXPECT_EQ_I64(step(dir, k_goldens[i], palette), 0);
	}
	return 0;
}

/* The palette's ramp names are views into its text, so the text outlives every step. */
static int with_palette(const char *dir, golden_step step)
{
	tracer_palette palette;
	void *text = NULL;
	int result = load_palette(&palette, &text);
	if (result == 0) {
		result = each_golden(dir, step, &palette);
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

static int render_model(const char *text, size_t size, const tracer_palette *palette, uint8_t *color, uint8_t *shadow)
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

static int render_golden(const char *name, const tracer_palette *palette, uint8_t *color, uint8_t *shadow)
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
	for (int32_t y = 0; y < CELL_HEIGHT; y++) {
		for (int32_t x = 0; x < STRIP_WIDTH; x++) {
			const uint8_t golden = golden_index(png, x, y);
			const uint8_t rendered = pixels[(y * STRIP_WIDTH) + x];
			if (golden != rendered && differences == 0) {
				(void)fprintf(stderr, "%s: first difference at (%d, %d), golden %d, rendered %d\n", path, (int)x,
					(int)y, (int)golden, (int)rendered);
			}
			differences += golden != rendered ? 1 : 0;
		}
	}
	return differences;
}

static int check_surface(const SDL_Surface *png, const char *path, const uint8_t *pixels)
{
	OT_EXPECT_EQ_I64(png->format, SDL_PIXELFORMAT_INDEX8);
	OT_EXPECT(png->w == STRIP_WIDTH && png->h == CELL_HEIGHT);
	OT_EXPECT_EQ_I64(count_differences(png, path, pixels), 0);
	return 0;
}

static int check_png(const char *dir, const char *name, const char *suffix, const uint8_t *pixels)
{
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, dir, name, suffix), 0);
	SDL_Surface *png = SDL_LoadPNG(path);
	OT_EXPECT(png != NULL);
	const int result = check_surface(png, path, pixels);
	SDL_DestroySurface(png);
	return result;
}

static int check_golden(const char *dir, const char *name, const tracer_palette *palette)
{
	strip rendered;
	OT_EXPECT_EQ_I64(render_golden(name, palette, rendered.color, rendered.shadow), 0);
	OT_EXPECT_EQ_I64(check_png(dir, name, ".png", rendered.color), 0);
	OT_EXPECT_EQ_I64(check_png(dir, name, ".shadow.png", rendered.shadow), 0);
	return 0;
}

static int test_renders_match_the_golden_images_exactly(void)
{
	return with_palette(OT_GOLDEN_DIR, check_golden);
}

static int write_png(
	const char *dir, const char *name, const char *suffix, const tracer_palette *palette, const uint8_t *pixels)
{
	char path[PATH_SIZE];
	OT_EXPECT_EQ_I64(path_of(path, dir, name, suffix), 0);
	OT_EXPECT_EQ_I64(tracer_png_save(path, palette, STRIP_WIDTH, CELL_HEIGHT, pixels), OT_OK);
	return 0;
}

static int write_golden(const char *dir, const char *name, const tracer_palette *palette)
{
	strip rendered;
	OT_EXPECT_EQ_I64(render_golden(name, palette, rendered.color, rendered.shadow), 0);
	OT_EXPECT_EQ_I64(write_png(dir, name, ".png", palette, rendered.color), 0);
	OT_EXPECT_EQ_I64(write_png(dir, name, ".shadow.png", palette, rendered.shadow), 0);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_renders_match_the_golden_images_exactly),
};

int main(int argc, char **argv)
{
	if (argc == WRITE_ARGC && strcmp(argv[FLAG_ARG], k_write_flag) == 0) {
		return with_palette(argv[DIR_ARG], write_golden);
	}
	if (argc != 1) {
		(void)fprintf(stderr, "usage: %s [%s DIR]\n", argv[0], k_write_flag);
		return USAGE_EXIT;
	}
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
