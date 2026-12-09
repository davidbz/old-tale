#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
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
	STRAIGHT = 10,
	DIAGONAL = 14,
	NONE = -1,
	RANDOM_MAPS = 1000,
	SEARCHES_PER_MAP = 4,
	RANDOM_SIDE = 12,
	RANDOM_WALLS = 3,
	RANDOM_TERRAINS = 12,
	COSTLY_MIN = 3,
	POND_ROW = 17,
	POND_WEST = 18,
	POND_EAST = 29,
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
#define LATE_TIE_ROWS { "...", ".#.", "##.", ".#." }
#define RIVER_ROWS { "..........#.........", "..........#.........", "..........#........." }

static const path_case k_cases[] = {
	{ "straight run: one waypoint", { "...." }, FOOT, { 0, 0 }, { 3, 0 }, true, 1, { { 3, 0 } } },
	{ "diagonal run: one waypoint", { "...", "...", "..." }, FOOT, { 0, 0 }, { 2, 2 }, true, 1, { { 2, 2 } } },
	{ "no corner cut past water", { "..", ".#" }, FOOT, { 0, 1 }, { 1, 0 }, true, 2, { { 0, 0 }, { 1, 0 } } },
	{ "walled in: h, g tie, lower index", { "...", ".##", ".#." }, FOOT, { 0, 0 }, { 2, 2 }, false, 1, { { 2, 0 } } },
	{ "pond: h ties, the start is cheapest", POND_ROWS, FOOT, { 2, 4 }, { 2, 2 }, false, 0, { { 0 } } },
	{ "h, g tie closed late: lower index", LATE_TIE_ROWS, FOOT, { 2, 0 }, { 0, 3 }, false, 2, { { 0, 0 }, { 0, 1 } } },
	{ "impassable target: beside it", { "...#" }, FOOT, { 0, 0 }, { 3, 0 }, false, 1, { { 2, 0 } } },
	{ "river: the near bank", RIVER_ROWS, TRACKED, { 2, 1 }, { 10, 1 }, false, 1, { { 9, 1 } } },
	{ "far bank: the near bank", RIVER_ROWS, TRACKED, { 2, 1 }, { 11, 1 }, false, 1, { { 9, 1 } } },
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

static const int64_t k_bad_path = -1;
static const int64_t k_unreached = INT64_MAX;
static const uint32_t k_lcg_seed = 20261208U;
static const uint32_t k_lcg_multiplier = 1664525U;
static const uint32_t k_lcg_increment = 1013904223U;
static const uint32_t k_lcg_shift = 16U;

static bool init_crossroads(sim_state *state)
{
	static sim_terrain terrain;
	static sim_map map;
	size_t terrain_size = 0;
	size_t map_size = 0;
	int32_t line = 0;
	char *terrain_text = SDL_LoadFile(OT_DATA_DIR "/terrain.tbl", &terrain_size);
	char *map_text = SDL_LoadFile(OT_DATA_DIR "/maps/crossroads_small.map", &map_size);
	const bool parsed = (bool)(terrain_text != NULL && map_text != NULL &&
		sim_terrain_parse(terrain_text, (int32_t)terrain_size, &terrain, &line) == OT_OK &&
		sim_map_parse(map_text, (int32_t)map_size, &terrain, &map, &line) == OT_OK);
	if (parsed) {
		init(state, &map, &terrain);
	}
	SDL_free(map_text);
	SDL_free(terrain_text);
	return parsed;
}

static int32_t magnitude(int32_t value)
{
	return value < 0 ? -value : value;
}

static int32_t sign(int32_t value)
{
	return (value > 0) - (value < 0);
}

static int32_t octile(int32_t dx, int32_t dy)
{
	const int32_t small = magnitude(dx) < magnitude(dy) ? magnitude(dx) : magnitude(dy);
	const int32_t big = magnitude(dx) + magnitude(dy) - small;
	return (STRAIGHT * (big - small)) + (DIAGONAL * small);
}

static int32_t cost_at(const sim_state *state, sim_movement movement, int32_t x, int32_t y)
{
	if (x < 0 || y < 0 || x >= state->map.width || y >= state->map.height) {
		return SIM_IMPASSABLE;
	}
	return state->cost[movement][(y * state->map.width) + x];
}

/* SIM_IMPASSABLE when the step leaves the map, enters an impassable tile, or cuts a corner past one. */
static int32_t step_cost(const sim_state *state, sim_movement movement, sim_tile at, int32_t dx, int32_t dy)
{
	const int32_t entered = cost_at(state, movement, at.x + dx, at.y + dy);
	const bool diagonal = (bool)(dx != 0 && dy != 0);
	if (entered == SIM_IMPASSABLE) {
		return SIM_IMPASSABLE;
	}
	if (diagonal &&
		(cost_at(state, movement, at.x + dx, at.y) == SIM_IMPASSABLE ||
			cost_at(state, movement, at.x, at.y + dy) == SIM_IMPASSABLE)) {
		return SIM_IMPASSABLE;
	}
	return (diagonal ? DIAGONAL : STRAIGHT) * entered;
}

/* The cost of walking the path a tile at a time, or k_bad_path when a run between waypoints is not one straight or
 * diagonal line, continues the run before it, or takes an illegal step. */
static int64_t walk(const sim_state *state, sim_movement movement, sim_tile from, const path *found)
{
	int64_t total = 0;
	sim_tile at = from;
	sim_tile last_step = { 0, 0 };
	for (int32_t i = 0; i < found->len; i++) {
		const int32_t dx = found->tile[i].x - at.x;
		const int32_t dy = found->tile[i].y - at.y;
		const sim_tile step = { sign(dx), sign(dy) };
		if ((dx != 0 && dy != 0 && magnitude(dx) != magnitude(dy)) ||
			(step.x == last_step.x && step.y == last_step.y)) {
			return k_bad_path;
		}
		for (; at.x != found->tile[i].x || at.y != found->tile[i].y; at.x += step.x, at.y += step.y) {
			const int32_t cost = step_cost(state, movement, at, step.x, step.y);
			if (cost == SIM_IMPASSABLE) {
				return k_bad_path;
			}
			total += cost;
		}
		last_step = step;
	}
	return total;
}

static int32_t closest_open(const int64_t *dist, const bool *done, int32_t tiles)
{
	int32_t best = NONE;
	for (int32_t i = 0; i < tiles; i++) {
		if (!done[i] && dist[i] != k_unreached && (best == NONE || dist[i] < dist[best])) {
			best = i;
		}
	}
	return best;
}

static void relax_neighbors(const sim_state *state, sim_movement movement, int64_t *dist, int32_t tile)
{
	const int32_t width = state->map.width;
	const sim_tile at = { tile % width, tile / width };
	for (int32_t y = at.y - 1; y <= at.y + 1; y++) {
		for (int32_t x = at.x - 1; x <= at.x + 1; x++) {
			const int32_t cost = step_cost(state, movement, at, x - at.x, y - at.y);
			const bool on_map = (bool)(x >= 0 && y >= 0 && x < width && y < state->map.height);
			if (on_map && cost != SIM_IMPASSABLE && dist[tile] + cost < dist[(y * width) + x]) {
				dist[(y * width) + x] = dist[tile] + cost;
			}
		}
	}
}

static void dijkstra(const sim_state *state, sim_movement movement, sim_tile from, int64_t *dist)
{
	static bool done[SIM_MAX_MAP_TILES];
	const int32_t width = state->map.width;
	const int32_t tiles = width * state->map.height;
	for (int32_t i = 0; i < tiles; i++) {
		dist[i] = k_unreached;
		done[i] = false;
	}
	dist[(from.y * width) + from.x] = 0;
	for (int32_t best = closest_open(dist, done, tiles); best != NONE; best = closest_open(dist, done, tiles)) {
		done[best] = true;
		relax_neighbors(state, movement, dist, best);
	}
}

/* The target when it is reachable, or else the reachable tile nearest it, ties to the cheaper to reach, then the lower
 * index. */
static int32_t expected_end(const sim_state *state, const int64_t *dist, sim_tile to)
{
	const int32_t width = state->map.width;
	int32_t nearest = (to.y * width) + to.x;
	if (dist[nearest] != k_unreached) {
		return nearest;
	}
	int32_t nearest_distance = INT32_MAX;
	for (int32_t i = 0; i < width * state->map.height; i++) {
		const int32_t distance = octile((i % width) - to.x, (i / width) - to.y);
		const bool as_near_and_cheaper = (bool)(distance == nearest_distance && dist[i] < dist[nearest]);
		if (dist[i] != k_unreached && (distance < nearest_distance || as_near_and_cheaper)) {
			nearest = i;
			nearest_distance = distance;
		}
	}
	return nearest;
}

static bool region_is_what_dijkstra_reaches(
	const sim_state *state, sim_movement movement, sim_tile from, const int64_t *dist)
{
	const int32_t width = state->map.width;
	const uint16_t *region = state->region[movement];
	const uint16_t home = region[(from.y * width) + from.x];
	uint32_t reached = 0;
	bool same = (bool)(home != SIM_NO_REGION);
	for (int32_t i = 0; i < width * state->map.height; i++) {
		reached += dist[i] != k_unreached ? 1U : 0U;
		same = (bool)(same && (region[i] == home) == (dist[i] != k_unreached));
	}
	return (bool)(same && state->region_tiles[movement][home] == reached);
}

static bool matches_dijkstra(sim_state *state, sim_movement movement, sim_tile from, sim_tile to)
{
	static int64_t dist[SIM_MAX_MAP_TILES];
	dijkstra(state, movement, from, dist);
	const int32_t width = state->map.width;
	const int32_t end = expected_end(state, dist, to);
	const path found = find(state, movement, from, to);
	const sim_tile last = found.len > 0 ? found.tile[found.len - 1] : from;
	const int64_t cost = walk(state, movement, from, &found);
	const bool reached = (bool)(end == (to.y * width) + to.x);
	if (!found.cut_off && found.reached == reached && (last.y * width) + last.x == end && cost == dist[end] &&
		region_is_what_dijkstra_reaches(state, movement, from, dist)) {
		return true;
	}
	(void)fprintf(stderr, "(%d, %d) to (%d, %d) on %dx%d: cost %lld, expected %lld to tile %d\n", from.x, from.y, to.x,
		to.y, width, state->map.height, (long long)cost, (long long)dist[end], end);
	return false;
}

static int test_the_path_around_the_pond_is_legal_and_as_cheap_as_dijkstras(void)
{
	static sim_state state;
	OT_EXPECT(init_crossroads(&state));
	const sim_tile west = { POND_WEST, POND_ROW };
	const sim_tile east = { POND_EAST, POND_ROW };
	OT_EXPECT(matches_dijkstra(&state, TRACKED, west, east));
	return 0;
}

static uint32_t next_random(uint32_t *seed, uint32_t bound)
{
	*seed = (*seed * k_lcg_multiplier) + k_lcg_increment;
	return (*seed >> k_lcg_shift) % bound;
}

static sim_tile random_tile(const sim_map *map, uint32_t *seed)
{
	return (sim_tile){ (int32_t)next_random(seed, map->width), (int32_t)next_random(seed, map->height) };
}

typedef struct random_searches {
	sim_tile from[SEARCHES_PER_MAP];
	sim_tile to[SEARCHES_PER_MAP];
} random_searches;

/* Every search starts on the last terrain, which every class can cross. */
static random_searches random_map(sim_map *map, uint32_t *seed)
{
	map->width = (uint16_t)(1 + next_random(seed, RANDOM_SIDE));
	map->height = (uint16_t)(1 + next_random(seed, RANDOM_SIDE));
	for (int32_t i = 0; i < map->width * map->height; i++) {
		map->terrain[i] = (uint8_t)next_random(seed, RANDOM_TERRAINS);
	}
	random_searches searches;
	for (int32_t i = 0; i < SEARCHES_PER_MAP; i++) {
		searches.from[i] = random_tile(map, seed);
		searches.to[i] = random_tile(map, seed);
		map->terrain[(searches.from[i].y * map->width) + searches.from[i].x] = RANDOM_TERRAINS - 1;
	}
	return searches;
}

static int test_a_star_costs_what_dijkstra_costs_on_random_maps(void)
{
	static sim_state state;
	static sim_map map;
	static sim_terrain terrain = { .count = RANDOM_TERRAINS };
	for (uint32_t i = RANDOM_WALLS; i < RANDOM_TERRAINS; i++) {
		terrain.cost[FOOT][i] = (uint8_t)(i + 1 - RANDOM_WALLS);
	}
	uint32_t seed = k_lcg_seed;
	for (int32_t m = 0; m < RANDOM_MAPS; m++) {
		const random_searches searches = random_map(&map, &seed);
		init(&state, &map, &terrain);
		for (int32_t i = 0; i < SEARCHES_PER_MAP; i++) {
			OT_EXPECT(matches_dijkstra(&state, FOOT, searches.from[i], searches.to[i]));
		}
	}
	return 0;
}

static void random_costly_terrain(sim_terrain *terrain, uint32_t *seed)
{
	for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
		for (uint32_t i = RANDOM_WALLS; i < RANDOM_TERRAINS; i++) {
			terrain->cost[m][i] = (uint8_t)(COSTLY_MIN + next_random(seed, UINT8_MAX + 1 - COSTLY_MIN));
		}
	}
}

static bool costly_map_matches_dijkstra_for_every_class(sim_state *state, const random_searches *searches)
{
	for (int32_t c = 0; c < SIM_MOVEMENT_COUNT; c++) {
		if (state->min_cost[c] < COSTLY_MIN) {
			return false;
		}
		for (int32_t i = 0; i < SEARCHES_PER_MAP; i++) {
			if (!matches_dijkstra(state, (sim_movement)c, searches->from[i], searches->to[i])) {
				return false;
			}
		}
	}
	return true;
}

static int test_a_star_costs_what_dijkstra_costs_when_min_cost_is_above_1(void)
{
	static sim_state state;
	static sim_map map;
	static sim_terrain terrain = { .count = RANDOM_TERRAINS };
	uint32_t seed = k_lcg_seed;
	for (int32_t m = 0; m < RANDOM_MAPS; m++) {
		random_costly_terrain(&terrain, &seed);
		const random_searches searches = random_map(&map, &seed);
		init(&state, &map, &terrain);
		OT_EXPECT(costly_map_matches_dijkstra_for_every_class(&state, &searches));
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
	OT_TEST_CASE(test_the_path_around_the_pond_is_legal_and_as_cheap_as_dijkstras),
	OT_TEST_CASE(test_a_star_costs_what_dijkstra_costs_on_random_maps),
	OT_TEST_CASE(test_a_star_costs_what_dijkstra_costs_when_min_cost_is_above_1),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
