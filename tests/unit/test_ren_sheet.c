#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "ot_test.h"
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
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
