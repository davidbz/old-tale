#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "fuzz_target.h"
#include "sim/sim.h"

enum {
	SENTINEL_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
};

#define TERRAIN_GRASS "[terrain grass]\nfoot = 4\nwheeled = 4\ntracked = 4\n"
#define TERRAIN_MUD "[terrain mud]\nfoot = 6\nwheeled = 12\ntracked = 7\n"
#define TERRAIN_ROAD "[terrain road]\nfoot = 3\nwheeled = 2\ntracked = 3\n"
#define TERRAIN_WATER "[terrain water]\nfoot = 0\nwheeled = 0\ntracked = 0\n"

static const char k_terrain_text[] = TERRAIN_GRASS TERRAIN_MUD TERRAIN_ROAD TERRAIN_WATER;

static const ot_err k_errors[] = {
	OT_ERR_TBL_SYNTAX,
	OT_ERR_TBL_NUL,
	OT_ERR_TBL_CR,
	OT_ERR_TBL_NO_SECTION,
	OT_ERR_TBL_DUPLICATE_SECTION,
	OT_ERR_TBL_DUPLICATE_KEY,
	OT_ERR_TBL_FULL,
	OT_ERR_TBL_VALUE,
	OT_ERR_TBL_RANGE,
	OT_ERR_SIM_TABLE_UNKNOWN_SECTION,
	OT_ERR_SIM_TABLE_SECTION_NAME,
	OT_ERR_SIM_TABLE_UNKNOWN_KEY,
	OT_ERR_SIM_TABLE_MISSING_KEY,
	OT_ERR_SIM_TABLE_MISSING_SECTION,
	OT_ERR_SIM_MAP_VERSION,
	OT_ERR_SIM_MAP_SIZE,
	OT_ERR_SIM_MAP_LETTER,
	OT_ERR_SIM_MAP_UNKNOWN_TERRAIN,
	OT_ERR_SIM_MAP_TERRAIN_TWICE,
	OT_ERR_SIM_MAP_ROW_COUNT,
	OT_ERR_SIM_MAP_ROW_KEY,
	OT_ERR_SIM_MAP_ROW_LENGTH,
	OT_ERR_SIM_MAP_UNDECLARED_LETTER,
};

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "map_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool is_listed(ot_err err)
{
	for (size_t i = 0; i < sizeof k_errors / sizeof k_errors[0]; i++) {
		if (k_errors[i] == err) {
			return true;
		}
	}
	return false;
}

static int32_t line_count(const uint8_t *data, size_t size)
{
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	return lines;
}

static bool is_untouched(const sim_map *map)
{
	const uint8_t *bytes = (const uint8_t *)map;
	for (size_t i = 0; i < sizeof *map; i++) {
		if (bytes[i] != UNTOUCHED_BYTE) {
			return false;
		}
	}
	return true;
}

static void check_tiles(const sim_map *map, uint32_t terrain_count)
{
	if (map->width < 1 || map->width > SIM_MAX_MAP_SIDE || map->height < 1 || map->height > SIM_MAX_MAP_SIDE) {
		fail("a map side runs from 1 to SIM_MAX_MAP_SIDE", OT_OK);
	}
	const int32_t tiles = map->width * map->height;
	for (int32_t i = 0; i < SIM_MAX_MAP_TILES; i++) {
		if (i < tiles && map->terrain[i] >= terrain_count) {
			fail("every tile is a terrain of the table", OT_OK);
		}
		if (i >= tiles && map->terrain[i] != 0) {
			fail("every tile past the map is 0", OT_OK);
		}
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	sim_terrain terrain;
	int32_t line = SENTINEL_LINE;
	if (sim_terrain_parse(k_terrain_text, (int32_t)strlen(k_terrain_text), &terrain, &line) != OT_OK) {
		fail("the fuzz target's terrain table loads", OT_OK);
	}
	static sim_map map;
	memset(&map, UNTOUCHED_BYTE, sizeof map);
	const ot_err err = sim_map_parse((const char *)data, (int32_t)size, &terrain, &map, &line);
	if (err != OT_OK) {
		if (!is_listed(err)) {
			fail("the parser returns only table and map errors", err);
		}
		if (line < 1 || line > line_count(data, size)) {
			fail("an error names a line of the input", err);
		}
		if (!is_untouched(&map)) {
			fail("an error leaves the map untouched", err);
		}
		return 0;
	}
	if (line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_tiles(&map, terrain.count);
	return 0;
}
