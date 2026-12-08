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
#include "sim/sim.h"

#define HEADER "[map]\nversion = 1\nsize = 3 2\n"
#define GRASS_G "[terrain g]\nname = grass\n"
#define WATER_W "[terrain w]\nname = water\n"
#define LETTERS GRASS_G WATER_W
#define ROWS "[rows]\nr00 = gwg\nr01 = wgg\n"
#define MAP HEADER LETTERS ROWS
#define SIZED(size) "[map]\nversion = 1\nsize = " size "\n" LETTERS ROWS
#define WITH_ROWS(rows) HEADER LETTERS "[rows]\n" rows

enum {
	UNTOUCHED_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	WIDTH = 3,
	HEIGHT = 2,
	GRASS = 0,
	WATER = 2,
	FIRST_LINE = 1,
	VERSION_LINE = 2,
	SIZE_LINE = 3,
	LETTER_LINE = 4,
	LETTER_NAME_LINE = 5,
	SECOND_LETTER_LINE = 6,
	SECOND_LETTER_NAME_LINE = 7,
	ROWS_LINE = 8,
	FIRST_ROW_LINE = 9,
	SECOND_ROW_LINE = 10,
	AFTER_MAP_LINE = 11,
	ALPHABET = 'z' - 'a' + 1,
	SECTION_TEXT = 64,
	HEADER_TEXT = 1024,
	ROW_TEXT = 8 + SIM_MAX_MAP_SIDE,
	BIG_TEXT = HEADER_TEXT + (SIM_MAX_MAP_SIDE * ROW_TEXT),
	SHIPPED_WIDTH = 32,
	SHIPPED_HEIGHT = 24,
	CROSSING_LEFT = 15,
	CROSSING_RIGHT = 16,
	CROSSING_TOP = 11,
	CROSSING_BOTTOM = 12,
	FIELD_MUD_X = 5,
	FIELD_MUD_Y = 4,
	POND_X = 24,
	POND_Y = 17,
	PATH_SIZE = 512,
};

#define TERRAIN_GRASS "[terrain grass]\nfoot = 1\nwheeled = 1\ntracked = 1\n"
#define TERRAIN_MUD "[terrain mud]\nfoot = 2\nwheeled = 3\ntracked = 2\n"
#define TERRAIN_WATER "[terrain water]\nfoot = 0\nwheeled = 0\ntracked = 0\n"

static const char k_terrain_text[] = TERRAIN_GRASS TERRAIN_MUD TERRAIN_WATER;
static const uint8_t k_map_tiles[WIDTH * HEIGHT] = { GRASS, WATER, GRASS, WATER, GRASS, GRASS };

static sim_map g_map;

static ot_err parse_text(const char *text, int32_t len, sim_map *map, int32_t *line)
{
	sim_terrain terrain;
	int32_t terrain_line = UNTOUCHED_LINE;
	const ot_err err = sim_terrain_parse(k_terrain_text, (int32_t)strlen(k_terrain_text), &terrain, &terrain_line);
	if (err != OT_OK) {
		return err;
	}
	*line = UNTOUCHED_LINE;
	return sim_map_parse(text, len, &terrain, map, line);
}

static ot_err parse(const char *text, sim_map *map, int32_t *line)
{
	return parse_text(text, (int32_t)strlen(text), map, line);
}

static bool tiles_past_the_map_are_zero(const sim_map *map)
{
	for (int32_t i = map->width * map->height; i < SIM_MAX_MAP_TILES; i++) {
		if (map->terrain[i] != 0) {
			return false;
		}
	}
	return true;
}

static int test_letters_map_to_terrain_by_name_row_by_row(void)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(MAP, &g_map, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	OT_EXPECT(g_map.width == WIDTH && g_map.height == HEIGHT);
	OT_EXPECT(memcmp(g_map.terrain, k_map_tiles, sizeof k_map_tiles) == 0 && tiles_past_the_map_are_zero(&g_map));
	return 0;
}

typedef struct bad_case {
	const char *text;
	ot_err err;
	int32_t line;
} bad_case;

static const bad_case k_bad[] = {
	{ "", OT_ERR_SIM_TABLE_MISSING_SECTION, FIRST_LINE },
	{ HEADER LETTERS, OT_ERR_SIM_TABLE_MISSING_SECTION, FIRST_LINE },
	{ LETTERS ROWS, OT_ERR_SIM_TABLE_MISSING_SECTION, FIRST_LINE },
	{ MAP "[props]\n", OT_ERR_SIM_TABLE_UNKNOWN_SECTION, AFTER_MAP_LINE },
	{ "[map main]\nversion = 1\nsize = 3 2\n" LETTERS ROWS, OT_ERR_SIM_TABLE_SECTION_NAME, FIRST_LINE },
	{ HEADER "[terrain]\nname = grass\n" WATER_W ROWS, OT_ERR_SIM_TABLE_SECTION_NAME, LETTER_LINE },
	{ HEADER LETTERS "[rows all]\nr00 = gwg\nr01 = wgg\n", OT_ERR_SIM_TABLE_SECTION_NAME, ROWS_LINE },
	{ HEADER "seed = 1\n" LETTERS ROWS, OT_ERR_SIM_TABLE_UNKNOWN_KEY, LETTER_LINE },
	{ "[map]\nversion = 1\n" LETTERS ROWS, OT_ERR_SIM_TABLE_MISSING_KEY, FIRST_LINE },
	{ "[map]\nversion = 2\nsize = 3 2\n" LETTERS ROWS, OT_ERR_SIM_MAP_VERSION, VERSION_LINE },
	{ "[map]\nversion=1\n", OT_ERR_TBL_SYNTAX, VERSION_LINE },
	{ SIZED("3"), OT_ERR_TBL_VALUE, SIZE_LINE },
	{ SIZED("0 2"), OT_ERR_SIM_MAP_SIZE, SIZE_LINE },
	{ SIZED("257 2"), OT_ERR_SIM_MAP_SIZE, SIZE_LINE },
	{ SIZED("3 0"), OT_ERR_SIM_MAP_SIZE, SIZE_LINE },
	{ SIZED("3 257"), OT_ERR_SIM_MAP_SIZE, SIZE_LINE },
	{ HEADER "[terrain gg]\nname = grass\n" WATER_W ROWS, OT_ERR_SIM_MAP_LETTER, LETTER_LINE },
	{ HEADER "[terrain 1]\nname = grass\n" WATER_W ROWS, OT_ERR_SIM_MAP_LETTER, LETTER_LINE },
	{ HEADER "[terrain g]\nname = lava\n" WATER_W ROWS, OT_ERR_SIM_MAP_UNKNOWN_TERRAIN, LETTER_NAME_LINE },
	{ HEADER GRASS_G "[terrain w]\nname = grass\n" ROWS, OT_ERR_SIM_MAP_TERRAIN_TWICE, SECOND_LETTER_NAME_LINE },
	{ HEADER GRASS_G "[terrain g]\nname = water\n" ROWS, OT_ERR_TBL_DUPLICATE_SECTION, SECOND_LETTER_LINE },
	{ WITH_ROWS("r00 = gwg\n"), OT_ERR_SIM_MAP_ROW_COUNT, ROWS_LINE },
	{ WITH_ROWS("r00 = gwg\nr01 = wgg\nr02 = ggg\n"), OT_ERR_SIM_MAP_ROW_COUNT, ROWS_LINE },
	{ WITH_ROWS("r0 = gwg\nr01 = wgg\n"), OT_ERR_SIM_MAP_ROW_KEY, FIRST_ROW_LINE },
	{ WITH_ROWS("r01 = gwg\nr00 = wgg\n"), OT_ERR_SIM_MAP_ROW_KEY, FIRST_ROW_LINE },
	{ WITH_ROWS("r00 = gw\nr01 = wgg\n"), OT_ERR_SIM_MAP_ROW_LENGTH, FIRST_ROW_LINE },
	{ WITH_ROWS("r00 = gwg\nr01 = wggg\n"), OT_ERR_SIM_MAP_ROW_LENGTH, SECOND_ROW_LINE },
	{ WITH_ROWS("r00 = gwg\nr01 = wgm\n"), OT_ERR_SIM_MAP_UNDECLARED_LETTER, SECOND_ROW_LINE },
	{ WITH_ROWS("r00 = gwg\nr01 = wgG\n"), OT_ERR_SIM_MAP_UNDECLARED_LETTER, SECOND_ROW_LINE },
	{ WITH_ROWS("r00 = g g\nr01 = wgg\n"), OT_ERR_SIM_MAP_UNDECLARED_LETTER, FIRST_ROW_LINE },
};

static int test_each_bad_map_names_its_error_and_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad); i++) {
		int32_t line = UNTOUCHED_LINE;
		const ot_err got = parse(k_bad[i].text, &g_map, &line);
		if (got != k_bad[i].err || line != k_bad[i].line) {
			(void)fprintf(stderr, "case %zu: got %s at line %d, expected %s at line %d\n", i, ot_err_str(got), line,
				ot_err_str(k_bad[i].err), k_bad[i].line);
			return 1;
		}
	}
	return 0;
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

static int test_a_failed_parse_leaves_its_output_untouched(void)
{
	memset(&g_map, UNTOUCHED_BYTE, sizeof g_map);
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(parse(WITH_ROWS("r00 = gwg\nr01 = wgx\n"), &g_map, &line), OT_ERR_SIM_MAP_UNDECLARED_LETTER);
	OT_EXPECT(is_untouched(&g_map));
	return 0;
}

/* A terrain table of terrains named a to z, or the map's [terrain] sections that declare them. */
static int32_t write_alphabet(char *text, size_t size, bool table)
{
	int32_t len = 0;
	for (int32_t i = 0; i < ALPHABET; i++) {
		const char letter = (char)('a' + i);
		const size_t left = size - (size_t)len;
		if (table) {
			len += snprintf(text + len, left, "[terrain %c]\nfoot = 1\nwheeled = 1\ntracked = 1\n", letter);
			continue;
		}
		len += snprintf(text + len, left, "[terrain %c]\nname = %c\n", letter, letter);
	}
	return len;
}

static int32_t write_largest_map(char *text, size_t size)
{
	int32_t len = snprintf(text, size, "[map]\nversion = 1\nsize = %d %d\n", SIM_MAX_MAP_SIDE, SIM_MAX_MAP_SIDE);
	len += write_alphabet(text + len, size - (size_t)len, false);
	len += snprintf(text + len, size - (size_t)len, "[rows]\n");
	for (int32_t y = 0; y < SIM_MAX_MAP_SIDE; y++) {
		len += snprintf(text + len, size - (size_t)len, "r%02d = ", y);
		memset(text + len, 'z', SIM_MAX_MAP_SIDE);
		len += SIM_MAX_MAP_SIDE;
		text[len] = '\n';
		len++;
	}
	return len;
}

static int test_the_largest_map_has_256_rows_and_every_letter(void)
{
	static char terrain_text[SECTION_TEXT * ALPHABET];
	static char map_text[BIG_TEXT];
	sim_terrain terrain;
	int32_t line = UNTOUCHED_LINE;
	const int32_t terrain_len = write_alphabet(terrain_text, sizeof terrain_text, true);
	OT_EXPECT_EQ_I64(sim_terrain_parse(terrain_text, terrain_len, &terrain, &line), OT_OK);
	OT_EXPECT_EQ_I64(
		sim_map_parse(map_text, write_largest_map(map_text, sizeof map_text), &terrain, &g_map, &line), OT_OK);
	OT_EXPECT(g_map.width == SIM_MAX_MAP_SIDE && g_map.height == SIM_MAX_MAP_SIDE);
	OT_EXPECT_EQ_I64(g_map.terrain[SIM_MAX_MAP_TILES - 1], ALPHABET - 1);
	return 0;
}

static int load(const char *name, char **text, size_t *size)
{
	char path[PATH_SIZE];
	(void)snprintf(path, sizeof path, "%s/%s", OT_DATA_DIR, name);
	*text = SDL_LoadFile(path, size);
	OT_EXPECT(*text != NULL);
	return 0;
}

typedef struct named_tile {
	int32_t x;
	int32_t y;
	const char *terrain;
} named_tile;

static const named_tile k_shipped_tiles[] = {
	{ CROSSING_LEFT, CROSSING_TOP, "road" },
	{ CROSSING_RIGHT, CROSSING_TOP, "road" },
	{ CROSSING_LEFT, CROSSING_BOTTOM, "road" },
	{ CROSSING_RIGHT, CROSSING_BOTTOM, "road" },
	{ FIELD_MUD_X, FIELD_MUD_Y, "mud" },
	{ POND_X, POND_Y, "water" },
};

static bool shipped_tiles_are_named(const sim_map *map, const sim_terrain *terrain)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_shipped_tiles); i++) {
		const named_tile tile = k_shipped_tiles[i];
		const uint8_t kind = map->terrain[(tile.y * map->width) + tile.x];
		if (kind >= terrain->count || !core_str_eq(terrain->name[kind], tile.terrain)) {
			(void)fprintf(stderr, "tile (%d, %d) is not %s\n", tile.x, tile.y, tile.terrain);
			return false;
		}
	}
	return true;
}

static bool is_the_shipped_crossroads(
	const char *terrain_text, size_t terrain_size, const char *map_text, size_t map_size)
{
	sim_terrain terrain;
	int32_t line = UNTOUCHED_LINE;
	if (sim_terrain_parse(terrain_text, (int32_t)terrain_size, &terrain, &line) != OT_OK ||
		sim_map_parse(map_text, (int32_t)map_size, &terrain, &g_map, &line) != OT_OK) {
		(void)fprintf(stderr, "the shipped terrain or map fails at line %d\n", line);
		return false;
	}
	return (bool)(g_map.width == SHIPPED_WIDTH && g_map.height == SHIPPED_HEIGHT &&
		shipped_tiles_are_named(&g_map, &terrain));
}

static int test_the_shipped_map_loads_with_the_shipped_terrain(void)
{
	char *terrain_text = NULL;
	char *map_text = NULL;
	size_t terrain_size = 0;
	size_t map_size = 0;
	OT_EXPECT(load("terrain.tbl", &terrain_text, &terrain_size) == 0 &&
		load("maps/crossroads_small.map", &map_text, &map_size) == 0);
	const bool crossroads = is_the_shipped_crossroads(terrain_text, terrain_size, map_text, map_size);
	SDL_free(map_text);
	SDL_free(terrain_text);
	OT_EXPECT(crossroads);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_letters_map_to_terrain_by_name_row_by_row),
	OT_TEST_CASE(test_each_bad_map_names_its_error_and_line),
	OT_TEST_CASE(test_a_failed_parse_leaves_its_output_untouched),
	OT_TEST_CASE(test_the_largest_map_has_256_rows_and_every_letter),
	OT_TEST_CASE(test_the_shipped_map_loads_with_the_shipped_terrain),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
