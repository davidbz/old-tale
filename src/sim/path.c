#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "sim/sim.h"

enum {
	STRAIGHT_STEP = 10,
	DIAGONAL_STEP = 14,
	NEIGHBORS = 8,
	HEAP_BRANCHES = 2,
};

static_assert(SIM_MAX_MAP_TILES <= UINT16_MAX + 1, "a tile index fits in the scratch's 16-bit fields");
static_assert(
	SIM_MAX_MAP_TILES - 1U < (UINT64_C(1) << (uint32_t)SIM_PATH_KEY_TILE_BITS), "every tile index fits the key");
static_assert(
	(uint64_t)UINT8_MAX * DIAGONAL_STEP * (SIM_MAX_MAP_SIDE - 1) < (UINT64_C(1) << (uint32_t)SIM_PATH_KEY_H_BITS),
	"the worst h fits the key");
static_assert((uint64_t)UINT8_MAX * DIAGONAL_STEP * ((SIM_MAX_MAP_TILES - 1) + (SIM_MAX_MAP_SIDE - 1)) <
		(UINT64_C(1) << (uint32_t)SIM_PATH_KEY_F_BITS),
	"the worst f, the worst g over every tile plus the worst h, fits the key");

static const int32_t k_step_x[NEIGHBORS] = { 1, -1, 0, 0, 1, -1, 1, -1 };
static const int32_t k_step_y[NEIGHBORS] = { 0, 0, 1, -1, 1, 1, -1, -1 };

typedef struct path_grid {
	const uint8_t *cost;
	const uint16_t *region;
	int32_t width;
	int32_t height;
	uint32_t min_cost;
	int32_t target;
} path_grid;

static int32_t magnitude(int32_t value)
{
	return value < 0 ? -value : value;
}

static uint32_t octile_distance(int32_t dx, int32_t dy)
{
	const int32_t across = magnitude(dx);
	const int32_t along = magnitude(dy);
	const int32_t diagonal = across < along ? across : along;
	const int32_t straight = (across < along ? along : across) - diagonal;
	return (uint32_t)((STRAIGHT_STEP * straight) + (DIAGONAL_STEP * diagonal));
}

static uint32_t octile(const path_grid *grid, int32_t a, int32_t b)
{
	return octile_distance((a % grid->width) - (b % grid->width), (a / grid->width) - (b / grid->width));
}

static void place(sim_path_scratch *s, int32_t slot, sim_path_key key)
{
	s->open[slot] = key;
	s->slot[sim_path_key_tile(key)] = (uint16_t)slot;
}

static void sift_up(sim_path_scratch *s, int32_t slot)
{
	const sim_path_key key = s->open[slot];
	while (slot > 0) {
		const int32_t parent = (slot - 1) / HEAP_BRANCHES;
		if (key >= s->open[parent]) {
			break;
		}
		place(s, slot, s->open[parent]);
		slot = parent;
	}
	place(s, slot, key);
}

static void sift_down(sim_path_scratch *s, int32_t slot)
{
	const sim_path_key key = s->open[slot];
	for (;;) {
		int32_t child = (HEAP_BRANCHES * slot) + 1;
		if (child >= s->open_count) {
			break;
		}
		if (child + 1 < s->open_count && s->open[child + 1] < s->open[child]) {
			child++;
		}
		if (s->open[child] >= key) {
			break;
		}
		place(s, slot, s->open[child]);
		slot = child;
	}
	place(s, slot, key);
}

static sim_path_key pop(sim_path_scratch *s)
{
	const sim_path_key top = s->open[0];
	s->open_count--;
	s->open[0] = s->open[s->open_count];
	sift_down(s, 0);
	return top;
}

static void open_tile(sim_path_scratch *s, const path_grid *grid, int32_t tile, int32_t parent, uint32_t g)
{
	const uint32_t h = grid->min_cost * octile(grid, tile, grid->target);
	s->seen[tile] = s->search;
	s->g[tile] = g;
	s->parent[tile] = (uint16_t)parent;
	s->open[s->open_count] = sim_path_key_pack(g + h, h, (uint16_t)tile);
	s->open_count++;
	sift_up(s, s->open_count - 1);
}

/* The heuristic never overestimates and drops by at most a step's cost, so a closed tile's g is final. */
static void reach(sim_path_scratch *s, const path_grid *grid, int32_t from, int32_t to, uint32_t step)
{
	const uint32_t g = s->g[from] + (step * grid->cost[to]);
	if (s->seen[to] != s->search) {
		open_tile(s, grid, to, from, g);
		return;
	}
	if (g >= s->g[to]) {
		return;
	}
	const uint16_t slot = s->slot[to];
	assert(slot < s->open_count && sim_path_key_tile(s->open[slot]) == to);
	const uint32_t h = sim_path_key_h(s->open[slot]);
	s->g[to] = g;
	s->parent[to] = (uint16_t)from;
	s->open[slot] = sim_path_key_pack(g + h, h, (uint16_t)to);
	sift_up(s, slot);
}

static bool passable(const path_grid *grid, int32_t x, int32_t y)
{
	return (bool)(x >= 0 && y >= 0 && x < grid->width && y < grid->height &&
		grid->cost[(y * grid->width) + x] != SIM_IMPASSABLE);
}

static void expand(sim_path_scratch *s, const path_grid *grid, int32_t tile)
{
	const int32_t x = tile % grid->width;
	const int32_t y = tile / grid->width;
	for (int32_t i = 0; i < NEIGHBORS; i++) {
		const int32_t dx = k_step_x[i];
		const int32_t dy = k_step_y[i];
		if (passable(grid, x + dx, y + dy) && passable(grid, x + dx, y) && passable(grid, x, y + dy)) {
			const uint32_t step = dx != 0 && dy != 0 ? DIAGONAL_STEP : STRAIGHT_STEP;
			reach(s, grid, tile, tile + (dy * grid->width) + dx, step);
		}
	}
}

static void next_search(sim_path_scratch *s)
{
	if (s->search == UINT16_MAX) {
		memset(s->seen, 0, sizeof s->seen);
		s->search = 0;
	}
	s->search = (uint16_t)(s->search + 1U);
}

static bool nearer(const sim_path_scratch *s, sim_path_key a, sim_path_key b)
{
	if (sim_path_key_h(a) != sim_path_key_h(b)) {
		return sim_path_key_h(a) < sim_path_key_h(b);
	}
	const uint16_t a_tile = sim_path_key_tile(a);
	const uint16_t b_tile = sim_path_key_tile(b);
	if (s->g[a_tile] != s->g[b_tile]) {
		return s->g[a_tile] < s->g[b_tile];
	}
	return a_tile < b_tile;
}

typedef struct nearest_tiles {
	uint32_t h;
	int32_t count;
} nearest_tiles;

static void count_if_nearest(nearest_tiles *nearest, uint32_t h)
{
	if (h < nearest->h) {
		nearest->h = h;
		nearest->count = 0;
	}
	if (h == nearest->h) {
		nearest->count++;
	}
}

static nearest_tiles nearest_in_region(const path_grid *grid, uint16_t region)
{
	if (grid->region[grid->target] == region) {
		return (nearest_tiles){ 0, 1 };
	}
	const int32_t target_x = grid->target % grid->width;
	const int32_t target_y = grid->target / grid->width;
	nearest_tiles nearest = { UINT32_MAX, 0 };
	for (int32_t y = 0; y < grid->height; y++) {
		for (int32_t x = 0; x < grid->width; x++) {
			if (grid->region[(y * grid->width) + x] == region) {
				count_if_nearest(&nearest, grid->min_cost * octile_distance(x - target_x, y - target_y));
			}
		}
	}
	return nearest;
}

/* A closed tile's g and parent are final, so stopping once every nearest tile is closed changes no answer. */
static int32_t search(sim_path_scratch *s, const path_grid *grid, int32_t start, nearest_tiles nearest)
{
	next_search(s);
	s->open_count = 0;
	open_tile(s, grid, start, start, 0);
	sim_path_key best = s->open[0];
	for (int32_t left = nearest.count; left > 0;) {
		assert(s->open_count > 0);
		const sim_path_key top = pop(s);
		if (sim_path_key_h(top) == nearest.h) {
			best = nearer(s, top, best) ? top : best;
			left--;
		}
		expand(s, grid, sim_path_key_tile(top));
	}
	return sim_path_key_tile(best);
}

static sim_tile tile_at(const path_grid *grid, int32_t tile)
{
	return (sim_tile){ tile % grid->width, tile / grid->width };
}

static bool straight_through(const path_grid *grid, int32_t previous, int32_t tile, int32_t next)
{
	const sim_tile a = tile_at(grid, previous);
	const sim_tile b = tile_at(grid, tile);
	const sim_tile c = tile_at(grid, next);
	return (bool)(b.x - a.x == c.x - b.x && b.y - a.y == c.y - b.y);
}

static int32_t previous_waypoint_or_start(
	const sim_path_scratch *s, const path_grid *grid, int32_t start, int32_t waypoint)
{
	int32_t next = waypoint;
	int32_t tile = s->parent[waypoint];
	while (tile != start && straight_through(grid, s->parent[tile], tile, next)) {
		next = tile;
		tile = s->parent[tile];
	}
	return tile;
}

static int32_t count_waypoints(const sim_path_scratch *s, const path_grid *grid, int32_t start, int32_t end)
{
	int32_t count = 0;
	for (int32_t tile = end; tile != start; tile = previous_waypoint_or_start(s, grid, start, tile)) {
		count++;
	}
	return count;
}

static void write_first_waypoints(const sim_path_scratch *s, const path_grid *grid, int32_t start, int32_t end,
	int32_t count, sim_tile *out, int32_t capacity)
{
	int32_t k = count - 1;
	for (int32_t tile = end; tile != start; tile = previous_waypoint_or_start(s, grid, start, tile)) {
		if (k < capacity) {
			out[k] = tile_at(grid, tile);
		}
		k--;
	}
}

sim_path_found sim_path_find(
	sim_state *state, sim_movement movement, sim_tile from, sim_tile to, sim_tile *out, int32_t capacity)
{
	const int32_t width = state->map.width;
	const int32_t height = state->map.height;
	assert(from.x >= 0 && from.y >= 0 && from.x < width && from.y < height);
	assert(to.x >= 0 && to.y >= 0 && to.x < width && to.y < height);
	assert(capacity >= 0);
	const path_grid grid = {
		.cost = state->cost[movement],
		.region = state->region[movement],
		.width = width,
		.height = height,
		.min_cost = state->min_cost[movement],
		.target = (to.y * width) + to.x,
	};
	const int32_t start = (from.y * width) + from.x;
	assert(grid.cost[start] != SIM_IMPASSABLE);
	sim_path_scratch *s = &state->path_scratch;
	const int32_t end = search(s, &grid, start, nearest_in_region(&grid, grid.region[start]));
	const int32_t count = count_waypoints(s, &grid, start, end);
	write_first_waypoints(s, &grid, start, end, count, out, capacity);
	return (sim_path_found){
		.len = count < capacity ? count : capacity,
		.reached = end == grid.target,
		.cut_off = count > capacity,
	};
}
