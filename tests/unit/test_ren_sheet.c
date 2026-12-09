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

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_reads_a_tracer_sheet_in_32_directions),
	OT_TEST_CASE(test_reads_a_terrain_tile_in_one_direction),
	OT_TEST_CASE(test_reads_a_point_named_in_its_section),
	OT_TEST_CASE(test_each_bad_sheet_names_its_error_and_line),
	OT_TEST_CASE(test_rejects_a_33rd_point),
	OT_TEST_CASE(test_a_failed_parse_leaves_its_output_untouched),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
