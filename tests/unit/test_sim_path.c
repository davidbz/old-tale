#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ot_test.h"
#include "sim/sim.h"

enum {
	GRASS,
	MUD,
	WATER,
	TERRAINS,
};

#define FOOT SIM_MOVEMENT_FOOT
#define TRACKED SIM_MOVEMENT_TRACKED

enum {
	MUD_ON_FOOT = 2,
	CAPACITY = 256,
	MAX_ROWS = 5,
	MAX_WAYPOINTS = 3,
	MUD_WAYPOINTS = 3,
	CUT_OFF = 2,
	SECOND_SEARCH = 2,
};

static const sim_terrain k_terrain = {
	.count = TERRAINS,
	.cost = { { 1, MUD_ON_FOOT, SIM_IMPASSABLE }, { 1, MUD_ON_FOOT, SIM_IMPASSABLE }, { 1, 1, SIM_IMPASSABLE } },
};
static const char k_letters[] = ".m#";

typedef struct path {
	bool reached;
	bool cut_off;
	int32_t len;
	sim_tile tile[CAPACITY];
} path;

static void init(sim_state *state, const sim_map *map, const sim_terrain *terrain)
{
	static const sim_units k_no_units = { 0 };
	const sim_match match = { .player_count = 1, .map = map, .terrain = terrain, .units = &k_no_units };
	sim_init(state, &match);
}

static void init_rows(sim_state *state, const char *const rows[MAX_ROWS])
{
	static sim_map map;
	map.width = (uint16_t)strlen(rows[0]);
	map.height = 0;
	while (map.height < MAX_ROWS && rows[map.height] != NULL) {
		map.height++;
	}
	for (int32_t y = 0; y < map.height; y++) {
		for (int32_t x = 0; x < map.width; x++) {
			map.terrain[(y * map.width) + x] = (uint8_t)(strchr(k_letters, rows[y][x]) - k_letters);
		}
	}
	init(state, &map, &k_terrain);
}

static path find(sim_state *state, sim_movement movement, sim_tile from, sim_tile to)
{
	path found = { .len = 0 };
	const sim_path_found result = sim_path_find(state, movement, from, to, found.tile, CAPACITY);
	found.reached = result.reached;
	found.cut_off = result.cut_off;
	found.len = result.len;
	return found;
}

static bool is_path(const path *found, bool reached, const sim_tile *tiles, size_t count)
{
	bool same = (bool)(found->reached == reached && !found->cut_off && found->len == (int32_t)count);
	for (size_t i = 0; same && i < count; i++) {
		same = (bool)(found->tile[i].x == tiles[i].x && found->tile[i].y == tiles[i].y);
	}
	if (same) {
		return true;
	}
	(void)fprintf(stderr, "found a path to the %s:", found->reached ? "target" : "nearest tile");
	for (int32_t i = 0; i < found->len; i++) {
		(void)fprintf(stderr, " (%d, %d)", found->tile[i].x, found->tile[i].y);
	}
	(void)fprintf(stderr, "\n");
	return false;
}

typedef struct path_case {
	const char *name;
	const char *rows[MAX_ROWS];
	sim_movement movement;
	sim_tile from;
	sim_tile to;
	bool reached;
	int32_t len;
	sim_tile path[MAX_WAYPOINTS];
} path_case;

#define MUD_ROWS { ".......", ".#####.", ".mmmmm." }
#define POND_ROWS { ".....", ".###.", ".###.", ".###.", "....." }

static const path_case k_cases[] = {
	{ "straight run: one waypoint", { "...." }, FOOT, { 0, 0 }, { 3, 0 }, true, 1, { { 3, 0 } } },
	{ "diagonal run: one waypoint", { "...", "...", "..." }, FOOT, { 0, 0 }, { 2, 2 }, true, 1, { { 2, 2 } } },
	{ "no corner cut past water", { "..", ".#" }, FOOT, { 0, 1 }, { 1, 0 }, true, 2, { { 0, 0 }, { 1, 0 } } },
	{ "walled in: h, g tie, lower index", { "...", ".##", ".#." }, FOOT, { 0, 0 }, { 2, 2 }, false, 1, { { 2, 0 } } },
	{ "pond: h ties, the start is cheapest", POND_ROWS, FOOT, { 2, 4 }, { 2, 2 }, false, 0, { { 0 } } },
	{ "impassable target: beside it", { "...#" }, FOOT, { 0, 0 }, { 3, 0 }, false, 1, { { 2, 0 } } },
	{ "foot goes around the mud", MUD_ROWS, FOOT, { 0, 2 }, { 6, 2 }, true, 3, { { 0, 0 }, { 6, 0 }, { 6, 2 } } },
	{ "tracks cross the mud", MUD_ROWS, TRACKED, { 0, 2 }, { 6, 2 }, true, 1, { { 6, 2 } } },
	{ "a step costs the tile entered", { "..m", "m.." }, FOOT, { 0, 1 }, { 2, 0 }, true, 2, { { 1, 0 }, { 2, 0 } } },
	{ "f ties: lower h first", { "....", "...." }, FOOT, { 0, 0 }, { 3, 1 }, true, 2, { { 1, 1 }, { 3, 1 } } },
	{ "f ties on mud: h scales", { "mmmm", "mmmm" }, FOOT, { 0, 0 }, { 3, 1 }, true, 2, { { 1, 1 }, { 3, 1 } } },
	{ "f, h ties: lower index", { "...", ".#.", "..." }, FOOT, { 0, 0 }, { 2, 2 }, true, 2, { { 2, 0 }, { 2, 2 } } },
	{ "a path to its own start is empty", { "..." }, FOOT, { 1, 0 }, { 1, 0 }, true, 0, { { 0 } } },
};

static int test_each_hand_built_map_gives_its_exact_path(void)
{
	static sim_state state;
	for (size_t i = 0; i < OT_TEST_COUNT(k_cases); i++) {
		const path_case *c = &k_cases[i];
		init_rows(&state, c->rows);
		const path found = find(&state, c->movement, c->from, c->to);
		if (!is_path(&found, c->reached, c->path, (size_t)c->len)) {
			(void)fprintf(stderr, "%s\n", c->name);
			return 1;
		}
	}
	return 0;
}

static const sim_tile k_mud_from = { 0, 2 };
static const sim_tile k_mud_to = { 6, 2 };
static const sim_tile k_mud_path[MUD_WAYPOINTS] = { { 0, 0 }, { 6, 0 }, { 6, 2 } };

static int test_a_path_past_the_capacity_keeps_its_first_waypoints_and_is_cut_off(void)
{
	static sim_state state;
	static const char *const k_rows[MAX_ROWS] = MUD_ROWS;
	init_rows(&state, k_rows);
	sim_tile first[CUT_OFF];
	const sim_path_found found = sim_path_find(&state, FOOT, k_mud_from, k_mud_to, first, CUT_OFF);
	OT_EXPECT(found.reached);
	OT_EXPECT(found.cut_off);
	OT_EXPECT_EQ_I64(found.len, CUT_OFF);
	OT_EXPECT(memcmp(first, k_mud_path, sizeof first) == 0);
	return 0;
}

static int test_a_path_that_exactly_fits_is_not_cut_off(void)
{
	static sim_state state;
	static const char *const k_rows[MAX_ROWS] = MUD_ROWS;
	init_rows(&state, k_rows);
	sim_tile all[MUD_WAYPOINTS];
	const sim_path_found found = sim_path_find(&state, FOOT, k_mud_from, k_mud_to, all, MUD_WAYPOINTS);
	OT_EXPECT(found.reached);
	OT_EXPECT(!found.cut_off);
	OT_EXPECT_EQ_I64(found.len, MUD_WAYPOINTS);
	OT_EXPECT(memcmp(all, k_mud_path, sizeof all) == 0);
	return 0;
}

static int test_earlier_searches_change_neither_an_answer_nor_the_hash(void)
{
	static sim_state state;
	static const char *const k_rows[MAX_ROWS] = MUD_ROWS;
	init_rows(&state, k_rows);
	const uint64_t hash = sim_hash(&state);
	const sim_tile west = { 0, 2 };
	const sim_tile east = { 6, 2 };
	const sim_tile wall = { 3, 1 };
	const path first = find(&state, FOOT, west, east);
	(void)find(&state, FOOT, east, wall);
	(void)find(&state, TRACKED, east, west);
	const path again = find(&state, FOOT, west, east);
	OT_EXPECT(is_path(&again, first.reached, first.tile, (size_t)first.len));
	OT_EXPECT(sim_hash(&state) == hash);
	return 0;
}

/* Search 1 stamps the first two tiles and leaves the next two unstamped, and the 65536th search is the first past
 * 16 bits: a stale stamp on either pair would hide it. */
static int test_the_first_search_past_16_bits_starts_clean(void)
{
	static sim_state state;
	static const char *const k_rows[MAX_ROWS] = { "....#.." };
	init_rows(&state, k_rows);
	const sim_tile left = { 0, 0 };
	const sim_tile near = { 1, 0 };
	const sim_tile far = { 3, 0 };
	const sim_tile right = { 5, 0 };
	const sim_tile right_end = { 6, 0 };
	const path first = find(&state, FOOT, left, near);
	OT_EXPECT(is_path(&first, true, &near, 1));
	sim_tile waypoint;
	for (uint32_t search = SECOND_SEARCH; search <= UINT16_MAX; search++) {
		OT_EXPECT(sim_path_find(&state, FOOT, right, right_end, &waypoint, 1).reached);
	}
	const path past = find(&state, FOOT, left, far);
	OT_EXPECT(is_path(&past, true, &far, 1));
	return 0;
}

typedef struct key_fields {
	uint32_t f;
	uint32_t h;
	uint16_t tile;
} key_fields;

static const uint32_t k_max_f = (uint32_t)((UINT64_C(1) << (uint32_t)SIM_PATH_KEY_F_BITS) - 1U);
static const uint32_t k_max_h = (uint32_t)((UINT64_C(1) << (uint32_t)SIM_PATH_KEY_H_BITS) - 1U);
static const uint16_t k_max_tile = (uint16_t)((UINT64_C(1) << (uint32_t)SIM_PATH_KEY_TILE_BITS) - 1U);

static bool round_trips(key_fields fields)
{
	const sim_path_key key = sim_path_key_pack(fields.f, fields.h, fields.tile);
	return (bool)(sim_path_key_f(key) == fields.f && sim_path_key_h(key) == fields.h &&
		sim_path_key_tile(key) == fields.tile);
}

static int test_the_largest_f_h_and_tile_round_trip_through_a_key(void)
{
	const key_fields fields[] = {
		{ k_max_f, k_max_h, k_max_tile },
		{ k_max_f, 0, 0 },
		{ 0, k_max_h, 0 },
		{ 0, 0, k_max_tile },
	};
	for (size_t i = 0; i < OT_TEST_COUNT(fields); i++) {
		OT_EXPECT(round_trips(fields[i]));
	}
	return 0;
}

static bool lexicographic_before(key_fields a, key_fields b)
{
	if (a.f != b.f) {
		return a.f < b.f;
	}
	if (a.h != b.h) {
		return a.h < b.h;
	}
	return a.tile < b.tile;
}

enum {
	EDGES = 4,
	EDGE_KEYS = EDGES * EDGES * EDGES,
};

static void edge_fields(key_fields fields[EDGE_KEYS])
{
	const uint32_t f[EDGES] = { 0, 1, k_max_f - 1U, k_max_f };
	const uint32_t h[EDGES] = { 0, 1, k_max_h - 1U, k_max_h };
	const uint16_t tile[EDGES] = { 0, 1, (uint16_t)(k_max_tile - 1U), k_max_tile };
	int32_t count = 0;
	for (int32_t i = 0; i < EDGES; i++) {
		for (int32_t j = 0; j < EDGES; j++) {
			for (int32_t k = 0; k < EDGES; k++) {
				fields[count] = (key_fields){ f[i], h[j], tile[k] };
				count++;
			}
		}
	}
}

static int test_keys_order_as_f_then_h_then_tile(void)
{
	key_fields fields[EDGE_KEYS];
	edge_fields(fields);
	for (int32_t a = 0; a < EDGE_KEYS; a++) {
		const sim_path_key key_a = sim_path_key_pack(fields[a].f, fields[a].h, fields[a].tile);
		for (int32_t b = 0; b < EDGE_KEYS; b++) {
			const sim_path_key key_b = sim_path_key_pack(fields[b].f, fields[b].h, fields[b].tile);
			OT_EXPECT((key_a < key_b) == lexicographic_before(fields[a], fields[b]));
		}
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_hand_built_map_gives_its_exact_path),
	OT_TEST_CASE(test_a_path_past_the_capacity_keeps_its_first_waypoints_and_is_cut_off),
	OT_TEST_CASE(test_a_path_that_exactly_fits_is_not_cut_off),
	OT_TEST_CASE(test_earlier_searches_change_neither_an_answer_nor_the_hash),
	OT_TEST_CASE(test_the_first_search_past_16_bits_starts_clean),
	OT_TEST_CASE(test_the_largest_f_h_and_tile_round_trip_through_a_key),
	OT_TEST_CASE(test_keys_order_as_f_then_h_then_tile),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
