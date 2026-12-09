#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_render.h>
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
#include "render/load.h"
#include "render/sheet.h"

#define SHEET_HEAD "[sheet]\nversion = 1\n"
#define GRID_KEYS "frames = 2\ncell = 4 3\nanchor = 2 1\n"
#define ONE_DIRECTION SHEET_HEAD "directions = 1\n" GRID_KEYS
#define WITH_FRAMES(frames) SHEET_HEAD "directions = 1\nframes = " frames "\ncell = 4 3\nanchor = 2 1\n"
#define MOUNT(body) ONE_DIRECTION "[point turret_mount]\n" body

#define ITEM(variants) "[item]\nversion = 1\nvariants = " variants "\n"
#define HULL "[layer hull]\nparent = none\n"
#define TURRET "[layer turret]\nparent = hull\nmount = turret_mount\n"
#define WHOLE "[variant whole]\nhull = idle\nturret = idle fire\n"
#define WRECK(body) "[variant wreck]\n" body
#define IDLE "[animation idle]\nframe_ms = 1000\nloop = 1\n"
#define FIRE "[animation fire]\nframe_ms = 40 60\nloop = 0\n"
#define ANIMATIONS IDLE FIRE
#define AFTER_LAYERS() WHOLE WRECK("hull = idle\n") ANIMATIONS
#define GOOD_ITEM ITEM("whole wreck") HULL TURRET AFTER_LAYERS()
#define WITH_WRECK(body) ITEM("whole wreck") HULL TURRET WHOLE WRECK(body) ANIMATIONS
#define MINI_ITEM ITEM("whole") HULL TURRET "[variant whole]\nhull = idle\nturret = idle\n" IDLE
#define MINI_HULL ONE_CELL "[point turret_mount]\nkind = mount\nd00 = 0 -1\n"
#define ONE_CELL SHEET_HEAD "directions = 1\nframes = 1\ncell = 4 3\nanchor = 2 1\n"
#define WRONG_KIND_HULL ONE_CELL "[point turret_mount]\nkind = fire\nd00 = 0 -1\n"
#define TWO_FRAME_HULL MOUNT("kind = mount\nd00 = 0 -1\n")
#define TURRET_32 SHEET_HEAD "directions = 32\nframes = 1\ncell = 4 3\nanchor = 2 1\n"
#define WITH_IDLE(idle) ITEM("whole wreck") HULL TURRET WHOLE WRECK("hull = idle\n") idle FIRE

enum {
	UNTOUCHED_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	FIRST_LINE = 1,
	VERSION_LINE = 2,
	DIRECTIONS_LINE = 3,
	FRAMES_LINE = 4,
	CELL_LINE = 5,
	ANCHOR_LINE = 6,
	POINT_LINE = 7,
	POINT_KIND_LINE = 8,
	POINT_D00_LINE = 9,
	PATH_SIZE = 512,
	GOLDEN_CELL_WIDTH = 61,
	GOLDEN_CELL_HEIGHT = 40,
	GOLDEN_ANCHOR_X = 27,
	GOLDEN_ANCHOR_Y = 17,
	GOLDEN_FRAMES = 2,
	GOLDEN_LAST_DIRECTION = 31,
	GOLDEN_MUZZLE_LAST_X = 14,
	GOLDEN_MUZZLE_LAST_Y = -14,
	GOLDEN_SMOKE_X = -3,
	GOLDEN_SMOKE_Y = -3,
	GOLDEN_POINTS = 2,
	MOUNT_X = -3,
	MOUNT_Y = -14,
	GRID_SHAPE = 7,
	TILE_CELL_WIDTH = 33,
	TILE_CELL_HEIGHT = 18,
	TILE_ANCHOR_X = 17,
	TILE_ANCHOR_Y = 9,
	ITEM_VARIANTS_LINE = 3,
	ITEM_FOURTH_LINE = 4,
	TURRET_LINE = 6,
	HULL_MOUNT_LINE = 6,
	TURRET_PARENT_LINE = 7,
	WRECK_LINE = 12,
	WRECK_KEY_LINE = 13,
	IDLE_LINE = 14,
	IDLE_FRAME_MS_LINE = 15,
	IDLE_LOOP_LINE = 16,
	AFTER_ITEM_LINE = 20,
	GOOD_SHEETS = 4,
	IDLE_MS = 1000,
	FIRE_FRAMES = 2,
	FIRE_LAST_MS = 60,
	ITEM_TEXT = 4096,
};

static ren_grid g_grid;

static ot_err parse(const char *text, ren_grid *grid, int32_t *line)
{
	*line = UNTOUCHED_LINE;
	return ren_grid_parse(text, (int32_t)strlen(text), grid, line);
}

static int load_grid(const char *name, ren_grid *grid)
{
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/%s", OT_TRACER_GOLDEN_DIR, name);
	size_t size = 0;
	char *text = SDL_LoadFile(path, &size);
	OT_EXPECT(text != NULL);
	int32_t line = UNTOUCHED_LINE;
	const ot_err err = ren_grid_parse(text, (int32_t)size, grid, &line);
	SDL_free(text);
	OT_EXPECT_EQ_I64(err, OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	return 0;
}

static bool has_shape(const ren_grid *grid, const int32_t shape[GRID_SHAPE])
{
	const int32_t got[GRID_SHAPE] = {
		grid->directions,
		grid->frames,
		grid->cell[0],
		grid->cell[1],
		grid->anchor[0],
		grid->anchor[1],
		grid->point_count,
	};
	return (bool)(memcmp(got, shape, sizeof got) == 0);
}

static bool has_point(const ren_point *point, ren_point_kind kind, int32_t direction, int32_t x, int32_t y)
{
	return (bool)(point->kind == kind && point->offset[direction][0] == x && point->offset[direction][1] == y);
}

static int test_reads_a_tracer_sheet_in_32_directions(void)
{
	static const int32_t k_shape[GRID_SHAPE] = {
		REN_MAX_DIRECTIONS,
		GOLDEN_FRAMES,
		GOLDEN_CELL_WIDTH,
		GOLDEN_CELL_HEIGHT,
		GOLDEN_ANCHOR_X,
		GOLDEN_ANCHOR_Y,
		GOLDEN_POINTS,
	};
	OT_EXPECT_EQ_I64(load_grid("sheet.sheet", &g_grid), 0);
	OT_EXPECT(has_shape(&g_grid, k_shape));
	OT_EXPECT(has_point(
		&g_grid.point[0], REN_POINT_MUZZLE, GOLDEN_LAST_DIRECTION, GOLDEN_MUZZLE_LAST_X, GOLDEN_MUZZLE_LAST_Y));
	OT_EXPECT(has_point(&g_grid.point[1], REN_POINT_SMOKE, 0, GOLDEN_SMOKE_X, GOLDEN_SMOKE_Y));
	return 0;
}

static int test_reads_a_terrain_tile_in_one_direction(void)
{
	static const int32_t k_shape[GRID_SHAPE] = {
		1,
		1,
		TILE_CELL_WIDTH,
		TILE_CELL_HEIGHT,
		TILE_ANCHOR_X,
		TILE_ANCHOR_Y,
		0,
	};
	OT_EXPECT_EQ_I64(load_grid("tile.sheet", &g_grid), 0);
	OT_EXPECT(has_shape(&g_grid, k_shape));
	return 0;
}

static int test_reads_a_point_named_in_its_section(void)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(MOUNT("kind = mount\nd00 = -3 -14\n"), &g_grid, &line), OT_OK);
	OT_EXPECT_EQ_I64(g_grid.point_count, 1);
	OT_EXPECT(has_point(&g_grid.point[0], REN_POINT_MOUNT, 0, MOUNT_X, MOUNT_Y));
	const core_str name = g_grid.point[0].name;
	OT_EXPECT(name.len == (int32_t)strlen("turret_mount") && memcmp(name.ptr, "turret_mount", (size_t)name.len) == 0);
	return 0;
}

typedef struct bad_case {
	const char *text;
	ot_err err;
	int32_t line;
} bad_case;

static const bad_case k_bad[] = {
	{ "", OT_ERR_SHEET_MISSING_SECTION, FIRST_LINE },
	{ "[point a]\nkind = fire\n", OT_ERR_SHEET_MISSING_SECTION, FIRST_LINE },
	{ ONE_DIRECTION "[frame]\n", OT_ERR_SHEET_UNKNOWN_SECTION, POINT_LINE },
	{ "[sheet main]\nversion = 1\n", OT_ERR_SHEET_SECTION_NAME, FIRST_LINE },
	{ ONE_DIRECTION "[point]\nkind = fire\nd00 = 0 0\n", OT_ERR_SHEET_SECTION_NAME, POINT_LINE },
	{ ONE_DIRECTION "seed = 1\n", OT_ERR_SHEET_UNKNOWN_KEY, POINT_LINE },
	{ SHEET_HEAD "directions = 1\nframes = 2\ncell = 4 3\n", OT_ERR_SHEET_MISSING_KEY, FIRST_LINE },
	{ "[sheet]\nversion = 2\n", OT_ERR_SHEET_VERSION, VERSION_LINE },
	{ "[sheet]\nversion = 1.0\n", OT_ERR_TBL_VALUE, VERSION_LINE },
	{ SHEET_HEAD "directions = 8\n" GRID_KEYS, OT_ERR_SHEET_DIRECTIONS, DIRECTIONS_LINE },
	{ SHEET_HEAD "directions = 99999999999\n" GRID_KEYS, OT_ERR_SHEET_DIRECTIONS, DIRECTIONS_LINE },
	{ WITH_FRAMES("0"), OT_ERR_SHEET_RANGE, FRAMES_LINE },
	{ WITH_FRAMES("33"), OT_ERR_SHEET_RANGE, FRAMES_LINE },
	{ SHEET_HEAD "directions = 1\nframes = 2\ncell = 0 3\nanchor = 2 1\n", OT_ERR_SHEET_RANGE, CELL_LINE },
	{ SHEET_HEAD "directions = 1\nframes = 2\ncell = 4 513\nanchor = 2 1\n", OT_ERR_SHEET_RANGE, CELL_LINE },
	{ SHEET_HEAD "directions = 1\nframes = 2\ncell = 4\nanchor = 2 1\n", OT_ERR_TBL_VALUE, CELL_LINE },
	{ SHEET_HEAD "directions = 1\nframes = 2\ncell = 4 3\nanchor = 2 -513\n", OT_ERR_SHEET_RANGE, ANCHOR_LINE },
	{ MOUNT("d00 = 0 0\n"), OT_ERR_SHEET_MISSING_KEY, POINT_LINE },
	{ MOUNT("kind = hatch\nd00 = 0 0\n"), OT_ERR_SHEET_UNKNOWN_POINT_KIND, POINT_KIND_LINE },
	{ MOUNT("kind = mount\n"), OT_ERR_SHEET_MISSING_KEY, POINT_LINE },
	{ MOUNT("kind = mount\nd00 = 0 0\nd01 = 0 0\n"), OT_ERR_SHEET_UNKNOWN_KEY, POINT_D00_LINE + 1 },
	{ MOUNT("kind = mount\nd0 = 0 0\n"), OT_ERR_SHEET_UNKNOWN_KEY, POINT_D00_LINE },
	{ MOUNT("kind = mount\nd00 = 513 0\n"), OT_ERR_SHEET_RANGE, POINT_D00_LINE },
	{ MOUNT("kind = mount\nd00 = 0\n"), OT_ERR_TBL_VALUE, POINT_D00_LINE },
};

static int test_each_bad_sheet_names_its_error_and_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad); i++) {
		int32_t line = UNTOUCHED_LINE;
		const ot_err got = parse(k_bad[i].text, &g_grid, &line);
		if (got != k_bad[i].err || line != k_bad[i].line) {
			(void)fprintf(stderr, "case %zu: got %s at line %d, expected %s at line %d\n", i, ot_err_str(got), line,
				ot_err_str(k_bad[i].err), k_bad[i].line);
			return 1;
		}
	}
	return 0;
}

static int test_rejects_a_33rd_point(void)
{
	char text[PATH_SIZE * REN_MAX_POINTS] = ONE_DIRECTION;
	size_t len = strlen(text);
	for (int32_t i = 0; i <= REN_MAX_POINTS; i++) {
		len += (size_t)snprintf(text + len, sizeof text - len, "[point p%d]\nkind = fire\nd00 = 0 0\n", (int)i);
	}
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(text, &g_grid, &line), OT_ERR_SHEET_FULL);
	return 0;
}

static int test_a_failed_parse_leaves_its_output_untouched(void)
{
	memset(&g_grid, UNTOUCHED_BYTE, sizeof g_grid);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(MOUNT("kind = mount\n"), &g_grid, &line), OT_ERR_SHEET_MISSING_KEY);
	const uint8_t *bytes = (const uint8_t *)&g_grid;
	for (size_t i = 0; i < sizeof g_grid; i++) {
		OT_EXPECT_EQ_I64(bytes[i], UNTOUCHED_BYTE);
	}
	return 0;
}

static ren_manifest g_manifest;

static int test_reads_each_animation_s_frame_times(void)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(ren_manifest_parse(GOOD_ITEM, (int32_t)strlen(GOOD_ITEM), &g_manifest, &line), OT_OK);
	const ren_animation *idle = &g_manifest.animation[0];
	const ren_animation *fire = &g_manifest.animation[1];
	OT_EXPECT(idle->frames == 1 && idle->frame_ms[0] == IDLE_MS && idle->loop);
	OT_EXPECT(fire->frames == FIRE_FRAMES && fire->frame_ms[FIRE_FRAMES - 1] == FIRE_LAST_MS && !fire->loop);
	return 0;
}

static int test_lists_sheets_by_variant_then_layer(void)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(ren_manifest_parse(GOOD_ITEM, (int32_t)strlen(GOOD_ITEM), &g_manifest, &line), OT_OK);
	static const ren_sheet_key k_sheets[GOOD_SHEETS] = { { 0, 0, 0 }, { 0, 1, 0 }, { 0, 1, 1 }, { 1, 0, 0 } };
	OT_EXPECT_EQ_I64(g_manifest.sheet_count, GOOD_SHEETS);
	OT_EXPECT(memcmp(g_manifest.sheet, k_sheets, sizeof k_sheets) == 0);
	OT_EXPECT(g_manifest.layer[1].mount.len == (int32_t)strlen("turret_mount"));
	return 0;
}

static const bad_case k_bad_items[] = {
	{ "", OT_ERR_SHEET_MISSING_SECTION, FIRST_LINE },
	{ HULL IDLE, OT_ERR_SHEET_MISSING_SECTION, FIRST_LINE },
	{ GOOD_ITEM "[sound boom]\n", OT_ERR_SHEET_UNKNOWN_SECTION, AFTER_ITEM_LINE },
	{ "[item main]\nversion = 1\n", OT_ERR_SHEET_SECTION_NAME, FIRST_LINE },
	{ ITEM("whole") "[layer]\nparent = none\n", OT_ERR_SHEET_SECTION_NAME, ITEM_FOURTH_LINE },
	{ ITEM("whole") "seed = 1\n", OT_ERR_SHEET_UNKNOWN_KEY, ITEM_FOURTH_LINE },
	{ "[item]\nversion = 1\n" HULL, OT_ERR_SHEET_MISSING_KEY, FIRST_LINE },
	{ "[item]\nversion = 2\nvariants = whole\n", OT_ERR_SHEET_VERSION, VERSION_LINE },
	{ ITEM("whole Wreck"), OT_ERR_TBL_VALUE, ITEM_VARIANTS_LINE },
	{ ITEM("whole") "[layer none]\nparent = none\n", OT_ERR_SHEET_LAYER, ITEM_FOURTH_LINE },
	{ ITEM("whole") "[layer hull]\nmount = m\n", OT_ERR_SHEET_MISSING_KEY, ITEM_FOURTH_LINE },
	{ ITEM("whole") HULL "[layer turret]\nparent = body\nmount = m\n", OT_ERR_SHEET_LAYER, TURRET_PARENT_LINE },
	{ ITEM("whole") HULL "[layer turret]\nparent = Hull\nmount = m\n", OT_ERR_TBL_VALUE, TURRET_PARENT_LINE },
	{ ITEM("whole") HULL "[layer turret]\nparent = hull\n", OT_ERR_SHEET_MISSING_KEY, TURRET_LINE },
	{ ITEM("whole") "[layer hull]\nparent = none\nmount = m\n", OT_ERR_SHEET_LAYER, HULL_MOUNT_LINE },
	{ ITEM("whole") "[layer hull]\nparent = hull\nmount = m\n", OT_ERR_SHEET_LAYER, ITEM_FOURTH_LINE },
	{ ITEM("whole") "[layer hull]\nparent = turret\nmount = m\n" TURRET, OT_ERR_SHEET_LAYER, ITEM_FOURTH_LINE },
	{ WITH_IDLE("[animation idle]\nframe_ms = 0\nloop = 1\n"), OT_ERR_SHEET_RANGE, IDLE_FRAME_MS_LINE },
	{ WITH_IDLE("[animation idle]\nframe_ms = 1000\nloop = 2\n"), OT_ERR_SHEET_RANGE, IDLE_LOOP_LINE },
	{ WITH_IDLE("[animation idle]\nframe_ms = 1000\n"), OT_ERR_SHEET_MISSING_KEY, IDLE_LINE },
	{ ITEM("whole whole") HULL TURRET AFTER_LAYERS(), OT_ERR_SHEET_VARIANT, ITEM_VARIANTS_LINE },
	{ ITEM("whole") HULL TURRET AFTER_LAYERS(), OT_ERR_SHEET_VARIANT, WRECK_LINE },
	{ ITEM("whole wreck") HULL TURRET WHOLE ANIMATIONS, OT_ERR_SHEET_VARIANT, ITEM_VARIANTS_LINE },
	{ WITH_WRECK(""), OT_ERR_SHEET_VARIANT, WRECK_LINE },
	{ WITH_WRECK("body = idle\n"), OT_ERR_SHEET_UNKNOWN_KEY, WRECK_KEY_LINE },
	{ WITH_WRECK("hull = drive\n"), OT_ERR_SHEET_ANIMATION, WRECK_KEY_LINE },
	{ WITH_WRECK("hull = idle idle\n"), OT_ERR_SHEET_ANIMATION, WRECK_KEY_LINE },
	{ WITH_WRECK("turret = idle\n"), OT_ERR_SHEET_LAYER, WRECK_KEY_LINE },
};

static int test_each_bad_item_names_its_error_and_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_items); i++) {
		int32_t line = UNTOUCHED_LINE;
		const char *text = k_bad_items[i].text;
		const ot_err got = ren_manifest_parse(text, (int32_t)strlen(text), &g_manifest, &line);
		if (got != k_bad_items[i].err || line != k_bad_items[i].line) {
			(void)fprintf(stderr, "item case %zu: got %s at line %d, expected %s at line %d\n", i, ot_err_str(got),
				line, ot_err_str(k_bad_items[i].err), k_bad_items[i].line);
			return 1;
		}
	}
	return 0;
}

static int test_rejects_a_ninth_layer(void)
{
	char text[ITEM_TEXT] = ITEM("whole");
	size_t len = strlen(text);
	for (int32_t i = 0; i <= REN_MAX_LAYERS; i++) {
		len += (size_t)snprintf(text + len, sizeof text - len, "[layer l%d]\nparent = none\n", (int)i);
	}
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(ren_manifest_parse(text, (int32_t)len, &g_manifest, &line), OT_ERR_SHEET_FULL);
	return 0;
}

static ren_grid g_grids[REN_MAX_SHEETS];

static int check_mini(const char *hull, const char *turret, ot_err *err, int32_t *sheet)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(ren_manifest_parse(MINI_ITEM, (int32_t)strlen(MINI_ITEM), &g_manifest, &line), OT_OK);
	OT_EXPECT_EQ_I64(parse(hull, &g_grids[0], &line), OT_OK);
	OT_EXPECT_EQ_I64(parse(turret, &g_grids[1], &line), OT_OK);
	*err = ren_item_check(&g_manifest, g_grids, sheet);
	return 0;
}

static int test_an_item_checks_against_its_grids(void)
{
	ot_err err = OT_ERR_ARGS;
	int32_t sheet = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(check_mini(MINI_HULL, ONE_CELL, &err, &sheet), 0);
	OT_EXPECT_EQ_I64(err, OT_OK);
	OT_EXPECT_EQ_I64(sheet, UNTOUCHED_LINE);
	return 0;
}

typedef struct check_case {
	const char *hull;
	const char *turret;
	ot_err err;
	int32_t sheet;
} check_case;

static const check_case k_bad_checks[] = {
	{ TWO_FRAME_HULL, ONE_CELL, OT_ERR_SHEET_FRAMES, 0 },
	{ MINI_HULL, TURRET_32, OT_ERR_SHEET_DIRECTIONS, 1 },
	{ ONE_CELL, ONE_CELL, OT_ERR_SHEET_MOUNT, 0 },
	{ WRONG_KIND_HULL, ONE_CELL, OT_ERR_SHEET_MOUNT, 0 },
};

static int test_each_bad_grid_fails_the_item_check(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_checks); i++) {
		const check_case *c = &k_bad_checks[i];
		ot_err err = OT_OK;
		int32_t sheet = UNTOUCHED_LINE;
		OT_EXPECT_EQ_I64(check_mini(c->hull, c->turret, &err, &sheet), 0);
		if (err != c->err || sheet != c->sheet) {
			(void)fprintf(stderr, "check case %zu: got %s in sheet %d\n", i, ot_err_str(err), sheet);
			return 1;
		}
	}
	return 0;
}

enum {
	MINI_WIDTH = 4,
	MINI_HEIGHT = 3,
	PAINTED_X = 1,
	PAINTED_Y = 1,
	PAINTED_SHADE = 5,
	TARGET_SIDE = 8,
};

static const uint32_t k_background = 0x336699U;

static const uint32_t k_red_shift = 16U;
static const uint32_t k_green_shift = 8U;
static const uint32_t k_channel_mask = 0xffU;

typedef enum png_kind {
	PNG_GOOD,
	PNG_MISSING,
	PNG_RGBA,
	PNG_SHORT_PALETTE,
	PNG_WRONG_COLOR,
	PNG_INDEX_PAST_PALETTE,
	PNG_WIDE,
} png_kind;

typedef struct mini_case {
	const char *hull_sheet;
	png_kind png;
	ot_err err;
	const char *file;
	int32_t line;
} mini_case;

static core_palette g_palette;
static char *g_palette_text;
static SDL_Renderer *g_renderer;
static ren_item g_item;
static ren_load_error g_error;

static uint8_t painted_index(void)
{
	return (uint8_t)(CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * g_palette.faction_ramp) + PAINTED_SHADE);
}

static SDL_Color sdl_color(uint32_t rgb, int32_t index)
{
	return (SDL_Color){
		.r = (uint8_t)(rgb >> k_red_shift),
		.g = (uint8_t)((rgb >> k_green_shift) & k_channel_mask),
		.b = (uint8_t)(rgb & k_channel_mask),
		.a = index == CORE_PALETTE_TRANSPARENT ? SDL_ALPHA_TRANSPARENT : SDL_ALPHA_OPAQUE,
	};
}

static SDL_Palette *png_palette(png_kind png)
{
	const int32_t count = png == PNG_SHORT_PALETTE ? g_palette.color_count - 1 : g_palette.color_count;
	SDL_Color colors[CORE_PALETTE_MAX_COLORS];
	for (int32_t i = 0; i < count; i++) {
		colors[i] = sdl_color(g_palette.color[i], i);
	}
	colors[1] = png == PNG_WRONG_COLOR ? sdl_color(k_channel_mask, 1) : colors[1];
	SDL_Palette *palette = SDL_CreatePalette(count);
	if (palette != NULL && !SDL_SetPaletteColors(palette, colors, 0, count)) {
		SDL_DestroyPalette(palette);
		return NULL;
	}
	return palette;
}

static bool paint_indexed(SDL_Surface *surface, png_kind png)
{
	SDL_Palette *colors = png_palette(png);
	const bool set = (bool)(colors != NULL && SDL_SetSurfacePalette(surface, colors));
	SDL_DestroyPalette(colors);
	uint8_t *row = (uint8_t *)surface->pixels + ((ptrdiff_t)PAINTED_Y * surface->pitch);
	row[PAINTED_X] = png == PNG_INDEX_PAST_PALETTE ? (uint8_t)g_palette.color_count : painted_index();
	return set;
}

static int save_png(const char *path, png_kind png)
{
	const int width = png == PNG_WIDE ? MINI_WIDTH + 1 : MINI_WIDTH;
	const SDL_PixelFormat format = png == PNG_RGBA ? SDL_PIXELFORMAT_RGBA32 : SDL_PIXELFORMAT_INDEX8;
	SDL_Surface *surface = SDL_CreateSurface(width, MINI_HEIGHT, format);
	OT_EXPECT(surface != NULL);
	const bool painted = (bool)(png == PNG_RGBA || paint_indexed(surface, png));
	const bool saved = (bool)(painted && SDL_SavePNG(surface, path));
	SDL_DestroySurface(surface);
	OT_EXPECT(saved);
	return 0;
}

static int write_text(const char *path, const char *text)
{
	OT_EXPECT(SDL_SaveFile(path, text, strlen(text)));
	return 0;
}

static int write_mini(const mini_case *c)
{
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/mini.item", OT_OUT_DIR);
	OT_EXPECT_EQ_I64(write_text(path, MINI_ITEM), 0);
	(void)snprintf(path, sizeof path, "%s/mini.whole.turret.idle.sheet", OT_OUT_DIR);
	OT_EXPECT_EQ_I64(write_text(path, ONE_CELL), 0);
	(void)snprintf(path, sizeof path, "%s/mini.whole.hull.idle.sheet", OT_OUT_DIR);
	(void)SDL_RemovePath(path);
	OT_EXPECT(c->hull_sheet == NULL || write_text(path, c->hull_sheet) == 0);
	(void)snprintf(path, sizeof path, "%s/mini.whole.turret.idle.png", OT_OUT_DIR);
	OT_EXPECT_EQ_I64(save_png(path, PNG_GOOD), 0);
	(void)snprintf(path, sizeof path, "%s/mini.whole.hull.idle.png", OT_OUT_DIR);
	(void)SDL_RemovePath(path);
	return c->png == PNG_MISSING ? 0 : save_png(path, c->png);
}

static const mini_case k_good_mini = { MINI_HULL, PNG_GOOD, OT_OK, "", 0 };

static bool drawn_color(SDL_Texture *texture, int x, int y, uint32_t *rgb)
{
	const SDL_FRect cell = { 0, 0, MINI_WIDTH, MINI_HEIGHT };
	const SDL_Color below = sdl_color(k_background, 1);
	const bool cleared =
		(bool)(SDL_SetRenderDrawColor(g_renderer, below.r, below.g, below.b, below.a) && SDL_RenderClear(g_renderer));
	SDL_Surface *drawn = NULL;
	if (cleared && SDL_RenderTexture(g_renderer, texture, &cell, &cell)) {
		drawn = SDL_RenderReadPixels(g_renderer, NULL);
	}
	uint8_t r = 0;
	uint8_t g = 0;
	uint8_t b = 0;
	uint8_t a = 0;
	const bool read = (bool)(drawn != NULL && SDL_ReadSurfacePixel(drawn, x, y, &r, &g, &b, &a));
	SDL_DestroySurface(drawn);
	*rgb = ((uint32_t)r << k_red_shift) | ((uint32_t)g << k_green_shift) | (uint32_t)b;
	return read;
}

static int test_repaints_the_faction_ramp_for_each_faction(void)
{
	OT_EXPECT_EQ_I64(write_mini(&k_good_mini), 0);
	OT_EXPECT_EQ_I64(ren_item_load(g_renderer, &g_palette, OT_OUT_DIR, "mini", &g_item, &g_error), OT_OK);
	int failed = 0;
	for (int32_t f = 0; failed == 0 && f < g_palette.faction_count; f++) {
		uint32_t rgb = 0;
		const bool read = drawn_color(g_item.sheet[0].texture[f], PAINTED_X, PAINTED_Y, &rgb);
		failed = read && rgb == g_palette.faction_shade[f][PAINTED_SHADE] ? 0 : 1;
	}
	ren_item_free(&g_item);
	OT_EXPECT_EQ_I64(failed, 0);
	return 0;
}

static int test_a_clear_pixel_shows_what_is_below(void)
{
	OT_EXPECT_EQ_I64(write_mini(&k_good_mini), 0);
	OT_EXPECT_EQ_I64(ren_item_load(g_renderer, &g_palette, OT_OUT_DIR, "mini", &g_item, &g_error), OT_OK);
	uint32_t rgb = 0;
	const bool read = drawn_color(g_item.sheet[0].texture[0], 0, 0, &rgb);
	ren_item_free(&g_item);
	OT_EXPECT(read);
	OT_EXPECT_EQ_I64(rgb, k_background);
	return 0;
}

static int test_the_surface_keeps_the_master_palette(void)
{
	OT_EXPECT_EQ_I64(write_mini(&k_good_mini), 0);
	OT_EXPECT_EQ_I64(ren_item_load(g_renderer, &g_palette, OT_OUT_DIR, "mini", &g_item, &g_error), OT_OK);
	const SDL_Color got = SDL_GetSurfacePalette(g_item.sheet[0].surface)->colors[painted_index()];
	const SDL_Color want = sdl_color(g_palette.color[painted_index()], painted_index());
	ren_item_free(&g_item);
	OT_EXPECT(got.r == want.r && got.g == want.g && got.b == want.b && got.a == want.a);
	return 0;
}

static int copy_golden(const char *golden, const char *sheet, const char *suffix)
{
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/%s%s", OT_TRACER_GOLDEN_DIR, golden, suffix);
	size_t size = 0;
	void *bytes = SDL_LoadFile(path, &size);
	OT_EXPECT(bytes != NULL);
	(void)snprintf(path, sizeof path, "%s/%s%s", OT_OUT_DIR, sheet, suffix);
	const bool saved = SDL_SaveFile(path, bytes, size);
	SDL_free(bytes);
	OT_EXPECT(saved);
	return 0;
}

static int write_golden_item(const char *golden, const char *frame_ms)
{
	char text[PATH_SIZE];
	(void)snprintf(text, sizeof text,
		ITEM("whole") HULL "[variant whole]\nhull = idle\n[animation idle]\nframe_ms = %s\nloop = 1\n", frame_ms);
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/%s.item", OT_OUT_DIR, golden);
	OT_EXPECT_EQ_I64(write_text(path, text), 0);
	char sheet[PATH_SIZE];
	(void)snprintf(sheet, sizeof sheet, "%s.whole.hull.idle", golden);
	OT_EXPECT_EQ_I64(copy_golden(golden, sheet, ".sheet"), 0);
	OT_EXPECT_EQ_I64(copy_golden(golden, sheet, ".png"), 0);
	return 0;
}

static int load_golden(const char *golden, const char *frame_ms, int32_t directions)
{
	OT_EXPECT_EQ_I64(write_golden_item(golden, frame_ms), 0);
	OT_EXPECT_EQ_I64(ren_item_load(g_renderer, &g_palette, OT_OUT_DIR, golden, &g_item, &g_error), OT_OK);
	const ren_sheet *loaded = &g_item.sheet[0];
	const bool textured = (bool)(loaded->texture[g_palette.faction_count - 1] != NULL);
	const bool loaded_one = (bool)(g_item.manifest.sheet_count == 1 && g_item.grid[0].directions == directions);
	ren_item_free(&g_item);
	OT_EXPECT(textured && loaded_one);
	return 0;
}

static int test_loads_a_tracer_sheet_in_32_directions(void)
{
	return load_golden("sheet", "100 100", REN_MAX_DIRECTIONS);
}

static int test_loads_a_terrain_tile_in_one_direction(void)
{
	return load_golden("tile", "1000", 1);
}

static const mini_case k_bad_minis[] = {
	{ NULL, PNG_GOOD, OT_ERR_FILE_READ, "hull.idle.sheet", 0 },
	{ MINI_HULL, PNG_MISSING, OT_ERR_FILE_READ, "hull.idle.png", 0 },
	{ MINI_HULL, PNG_RGBA, OT_ERR_SHEET_PNG_FORMAT, "hull.idle.png", 0 },
	{ MINI_HULL, PNG_SHORT_PALETTE, OT_ERR_SHEET_PNG_PALETTE, "hull.idle.png", 0 },
	{ MINI_HULL, PNG_WRONG_COLOR, OT_ERR_SHEET_PNG_PALETTE, "hull.idle.png", 0 },
	{ MINI_HULL, PNG_INDEX_PAST_PALETTE, OT_ERR_SHEET_PNG_PALETTE, "hull.idle.png", 0 },
	{ MINI_HULL, PNG_WIDE, OT_ERR_SHEET_PNG_SIZE, "hull.idle.png", 0 },
	{ ONE_CELL, PNG_GOOD, OT_ERR_SHEET_MOUNT, "hull.idle.sheet", 0 },
	{ "[sheet]\nversion = 2\n", PNG_GOOD, OT_ERR_SHEET_VERSION, "hull.idle.sheet", VERSION_LINE },
};

static bool ends_with(const char *text, const char *suffix)
{
	const size_t len = strlen(text);
	return (bool)(len >= strlen(suffix) && strcmp(text + len - strlen(suffix), suffix) == 0);
}

static int test_each_bad_sheet_file_fails_the_load(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_minis); i++) {
		const mini_case *c = &k_bad_minis[i];
		OT_EXPECT_EQ_I64(write_mini(c), 0);
		const ot_err got = ren_item_load(g_renderer, &g_palette, OT_OUT_DIR, "mini", &g_item, &g_error);
		if (got != c->err || !ends_with(g_error.path, c->file) || g_error.line != c->line || g_item.text != NULL) {
			(void)fprintf(stderr, "case %zu: got %s at %s:%d, expected %s at %s:%d\n", i, ot_err_str(got), g_error.path,
				g_error.line, ot_err_str(c->err), c->file, c->line);
			return 1;
		}
	}
	return 0;
}

static int test_a_path_too_long_fails_the_load(void)
{
	char dir[REN_MAX_PATH + 1];
	memset(dir, 'a', REN_MAX_PATH);
	dir[REN_MAX_PATH] = '\0';
	OT_EXPECT_EQ_I64(ren_item_load(g_renderer, &g_palette, dir, "mini", &g_item, &g_error), OT_ERR_FILE_READ);
	return 0;
}

static int test_a_missing_item_fails_the_load(void)
{
	OT_EXPECT_EQ_I64(ren_item_load(g_renderer, &g_palette, OT_OUT_DIR, "absent", &g_item, &g_error), OT_ERR_FILE_READ);
	OT_EXPECT(ends_with(g_error.path, "/absent.item"));
	return 0;
}

#define PNG_SIGNATURE 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'
#define CHUNK(type, data) { type, data, sizeof(data) }
#define IHDR CHUNK("IHDR", k_ihdr)
#define PLTE CHUNK("PLTE", k_plte)
#define TRNS CHUNK("tRNS", k_trns)
#define IDAT CHUNK("IDAT", k_idat)
#define IEND { "IEND", k_idat, 0 }

enum {
	PNG_WIDTH = 4,
	PNG_HEIGHT = 3,
	INDEXED_DEPTH = 8,
	FOUR_BIT_DEPTH = 4,
	INDEXED = 3,
	RGBA = 6,
	OTHER_METHOD = 1,
	IHDR_BIT_DEPTH = 8,
	IHDR_COLOR_TYPE = 9,
	IHDR_COMPRESSION = 10,
	IHDR_FILTER = 11,
	IHDR_INTERLACE = 12,
	TRANSPARENT = 0,
	OPAQUE = 255,
	PNG_COLORS = 2,
	PNG_MAX_CHUNKS = 6,
	PNG_CAPACITY = 256,
	CHUNK_LENGTH_BYTES = 4,
	CHUNK_TYPE_BYTES = 4,
	BYTE_BITS = 8,
	UNTOUCHED_COLORS = -7,
};

typedef struct png_chunk {
	const char *type;
	const uint8_t *data;
	uint32_t length;
} png_chunk;

typedef struct png_file {
	uint8_t byte[PNG_CAPACITY];
	size_t size;
} png_file;

static const uint8_t k_ihdr[] = { 0, 0, 0, PNG_WIDTH, 0, 0, 0, PNG_HEIGHT, INDEXED_DEPTH, INDEXED, 0, 0, 0 };
static const uint8_t k_plte[] = { 0, 0, 0, 1, 2, 3 };
static const uint8_t k_plte_short[] = { 0, 0, 0, 1, 2 };
static const uint8_t k_trns[] = { TRANSPARENT, OPAQUE };
static const uint8_t k_trns_opaque[] = { OPAQUE, OPAQUE };
static const uint8_t k_idat[] = { 0 };
static const png_chunk k_good_png[PNG_MAX_CHUNKS] = { IHDR, PLTE, TRNS, IDAT, IEND };

static void put(png_file *png, const void *bytes, size_t size)
{
	memcpy(png->byte + png->size, bytes, size);
	png->size += size;
}

static void put_be32(png_file *png, uint32_t value)
{
	for (int32_t i = CHUNK_LENGTH_BYTES - 1; i >= 0; i--) {
		const uint8_t byte = (uint8_t)(value >> (uint32_t)(BYTE_BITS * i));
		put(png, &byte, 1);
	}
}

static void write_png(png_file *png, const png_chunk *chunks)
{
	static const uint8_t k_signature[] = { PNG_SIGNATURE };
	png->size = 0;
	put(png, k_signature, sizeof k_signature);
	for (int32_t i = 0; i < PNG_MAX_CHUNKS && chunks[i].type != NULL; i++) {
		const size_t type_at = png->size + CHUNK_LENGTH_BYTES;
		put_be32(png, chunks[i].length);
		put(png, chunks[i].type, CHUNK_TYPE_BYTES);
		put(png, chunks[i].data, chunks[i].length);
		put_be32(png, SDL_crc32(0, png->byte + type_at, CHUNK_TYPE_BYTES + chunks[i].length));
	}
}

static png_file g_png;

static int test_checks_a_png_and_reads_its_palette_size(void)
{
	write_png(&g_png, k_good_png);
	int32_t colors = UNTOUCHED_COLORS;
	OT_EXPECT_EQ_I64(ren_png_check(g_png.byte, g_png.size, &colors), OT_OK);
	OT_EXPECT_EQ_I64(colors, PNG_COLORS);
	return 0;
}

static int check_golden_png(const char *name)
{
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/%s", OT_TRACER_GOLDEN_DIR, name);
	size_t size = 0;
	uint8_t *png = SDL_LoadFile(path, &size);
	OT_EXPECT(png != NULL);
	int32_t colors = UNTOUCHED_COLORS;
	const ot_err err = ren_png_check(png, size, &colors);
	SDL_free(png);
	OT_EXPECT_EQ_I64(err, OT_OK);
	return 0;
}

static int test_passes_the_tracer_s_pngs(void)
{
	OT_EXPECT_EQ_I64(check_golden_png("sheet.png"), 0);
	OT_EXPECT_EQ_I64(check_golden_png("tile.png"), 0);
	return 0;
}

static const uint8_t k_bad_header_fields[][2] = {
	{ IHDR_BIT_DEPTH, FOUR_BIT_DEPTH },
	{ IHDR_COLOR_TYPE, RGBA },
	{ IHDR_COMPRESSION, OTHER_METHOD },
	{ IHDR_FILTER, OTHER_METHOD },
	{ IHDR_INTERLACE, OTHER_METHOD },
};

static int test_each_bad_header_field_fails_the_format(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_header_fields); i++) {
		uint8_t ihdr[sizeof k_ihdr];
		memcpy(ihdr, k_ihdr, sizeof ihdr);
		ihdr[k_bad_header_fields[i][0]] = k_bad_header_fields[i][1];
		const png_chunk chunks[PNG_MAX_CHUNKS] = { { "IHDR", ihdr, sizeof ihdr }, PLTE, TRNS, IDAT, IEND };
		write_png(&g_png, chunks);
		int32_t colors = UNTOUCHED_COLORS;
		OT_EXPECT_EQ_I64(ren_png_check(g_png.byte, g_png.size, &colors), OT_ERR_SHEET_PNG_FORMAT);
	}
	return 0;
}

static int test_rejects_a_chunk_with_a_wrong_crc(void)
{
	write_png(&g_png, k_good_png);
	g_png.byte[g_png.size - 1] ^= 1U;
	int32_t colors = UNTOUCHED_COLORS;
	OT_EXPECT_EQ_I64(ren_png_check(g_png.byte, g_png.size, &colors), OT_ERR_SHEET_PNG_CRC);
	OT_EXPECT_EQ_I64(colors, UNTOUCHED_COLORS);
	return 0;
}

static int test_rejects_a_byte_after_iend(void)
{
	write_png(&g_png, k_good_png);
	g_png.size++;
	int32_t colors = UNTOUCHED_COLORS;
	OT_EXPECT_EQ_I64(ren_png_check(g_png.byte, g_png.size, &colors), OT_ERR_SHEET_PNG_CHUNK);
	return 0;
}

static int test_rejects_a_palette_longer_than_the_file(void)
{
	static const png_chunk k_chunks[PNG_MAX_CHUNKS] = { IHDR, PLTE };
	write_png(&g_png, k_chunks);
	int32_t colors = UNTOUCHED_COLORS;
	OT_EXPECT_EQ_I64(ren_png_check(g_png.byte, g_png.size - 1, &colors), OT_ERR_SHEET_PNG_FORMAT);
	return 0;
}

typedef struct png_case {
	png_chunk chunk[PNG_MAX_CHUNKS];
	ot_err err;
} png_case;

static const png_case k_bad_pngs[] = {
	{ { PLTE, IHDR, TRNS, IDAT, IEND }, OT_ERR_SHEET_PNG_CHUNK },
	{ { IHDR, CHUNK("gAMA", k_trns), PLTE, TRNS, IDAT, IEND }, OT_ERR_SHEET_PNG_CHUNK },
	{ { IHDR, CHUNK("sRGB", k_idat), PLTE, TRNS, IDAT, IEND }, OT_ERR_SHEET_PNG_CHUNK },
	{ { IHDR, CHUNK("iCCP", k_idat), PLTE, TRNS, IDAT, IEND }, OT_ERR_SHEET_PNG_CHUNK },
	{ { IHDR, CHUNK("cHRM", k_idat), PLTE, TRNS, IDAT, IEND }, OT_ERR_SHEET_PNG_CHUNK },
	{ { IHDR, CHUNK("PLTE", k_plte_short), TRNS, IDAT, IEND }, OT_ERR_SHEET_PNG_PALETTE },
	{ { IHDR, PLTE, IDAT, IEND }, OT_ERR_SHEET_PNG_PALETTE },
	{ { IHDR, PLTE, CHUNK("tRNS", k_trns_opaque), IDAT, IEND }, OT_ERR_SHEET_PNG_PALETTE },
	{ { IHDR, PLTE, TRNS, IDAT }, OT_ERR_SHEET_PNG_FORMAT },
	{ { IHDR, PLTE, TRNS, IDAT, IEND, IDAT }, OT_ERR_SHEET_PNG_CHUNK },
};

static int test_each_bad_png_names_its_rule(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_pngs); i++) {
		write_png(&g_png, k_bad_pngs[i].chunk);
		int32_t colors = UNTOUCHED_COLORS;
		const ot_err got = ren_png_check(g_png.byte, g_png.size, &colors);
		if (got != k_bad_pngs[i].err || colors != UNTOUCHED_COLORS) {
			(void)fprintf(
				stderr, "png case %zu: got %s, expected %s\n", i, ot_err_str(got), ot_err_str(k_bad_pngs[i].err));
			return 1;
		}
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_reads_a_tracer_sheet_in_32_directions),
	OT_TEST_CASE(test_reads_a_terrain_tile_in_one_direction),
	OT_TEST_CASE(test_reads_a_point_named_in_its_section),
	OT_TEST_CASE(test_each_bad_sheet_names_its_error_and_line),
	OT_TEST_CASE(test_rejects_a_33rd_point),
	OT_TEST_CASE(test_a_failed_parse_leaves_its_output_untouched),
	OT_TEST_CASE(test_lists_sheets_by_variant_then_layer),
	OT_TEST_CASE(test_reads_each_animation_s_frame_times),
	OT_TEST_CASE(test_each_bad_item_names_its_error_and_line),
	OT_TEST_CASE(test_rejects_a_ninth_layer),
	OT_TEST_CASE(test_checks_a_png_and_reads_its_palette_size),
	OT_TEST_CASE(test_passes_the_tracer_s_pngs),
	OT_TEST_CASE(test_each_bad_header_field_fails_the_format),
	OT_TEST_CASE(test_rejects_a_chunk_with_a_wrong_crc),
	OT_TEST_CASE(test_rejects_a_byte_after_iend),
	OT_TEST_CASE(test_rejects_a_palette_longer_than_the_file),
	OT_TEST_CASE(test_each_bad_png_names_its_rule),
	OT_TEST_CASE(test_an_item_checks_against_its_grids),
	OT_TEST_CASE(test_each_bad_grid_fails_the_item_check),
	OT_TEST_CASE(test_repaints_the_faction_ramp_for_each_faction),
	OT_TEST_CASE(test_a_clear_pixel_shows_what_is_below),
	OT_TEST_CASE(test_the_surface_keeps_the_master_palette),
	OT_TEST_CASE(test_loads_a_tracer_sheet_in_32_directions),
	OT_TEST_CASE(test_loads_a_terrain_tile_in_one_direction),
	OT_TEST_CASE(test_each_bad_sheet_file_fails_the_load),
	OT_TEST_CASE(test_a_path_too_long_fails_the_load),
	OT_TEST_CASE(test_a_missing_item_fails_the_load),
};

static int start(SDL_Surface **target)
{
	size_t size = 0;
	g_palette_text = SDL_LoadFile(OT_DATA_DIR "/palette.tbl", &size);
	OT_EXPECT(g_palette_text != NULL);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(core_palette_load(g_palette_text, (int32_t)size, &g_palette, &line), OT_OK);
	*target = SDL_CreateSurface(TARGET_SIDE, TARGET_SIDE, SDL_PIXELFORMAT_RGBA32);
	OT_EXPECT(*target != NULL);
	g_renderer = SDL_CreateSoftwareRenderer(*target);
	OT_EXPECT(g_renderer != NULL);
	return 0;
}

int main(void)
{
	SDL_Surface *target = NULL;
	const int result = start(&target) == 0 ? ot_test_run(k_tests, OT_TEST_COUNT(k_tests)) : 1;
	SDL_DestroyRenderer(g_renderer);
	SDL_DestroySurface(target);
	SDL_free(g_palette_text);
	return result;
}
