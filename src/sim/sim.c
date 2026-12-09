#include "sim/sim.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/fx.h"
#include "core/rng.h"
#include "core/str.h"

enum {
	FIRST_GENERATION = 1,
	DRIVE_ARCS_PER_TURN = 16,
	DRIVE_ARC = CORE_ANGLE_FULL_TURN / DRIVE_ARCS_PER_TURN,
	RING_OCTANTS = 8,
	HASHED_UNIT_TYPE_SIZE = 8,
	HASHED_TERRAIN_SIZE = 616,
};

static_assert(SIM_MAX_ENTITIES <= UINT16_MAX + 1, "an entity index fits in the handle's 16 index bits");

static const uint32_t k_generation_shift = SIM_ENTITY_GENERATION_SHIFT;
static const uint32_t k_index_mask = 0xFFFFU;
static const uint32_t k_byte_bits = 8U;
static const uint64_t k_byte_mask = 0xFFU;

static const uint64_t k_rng_stream = 0;
static const core_fx k_tile_center = CORE_FX_ONE / 2;
static const uint64_t k_fnv_offset_basis = 0xcbf29ce484222325ULL;
static const uint64_t k_fnv_prime = 0x100000001b3ULL;

enum {
	SIDES = 4,
};

static const int32_t k_side_x[SIDES] = { 1, -1, 0, 0 };
static const int32_t k_side_y[SIDES] = { 0, 0, 1, -1 };

static uint16_t next_generation(uint16_t generation)
{
	if (generation == UINT16_MAX) {
		return FIRST_GENERATION;
	}
	return (uint16_t)(generation + 1U);
}

static core_fx tile_center(uint8_t tile)
{
	return (tile * CORE_FX_ONE) + k_tile_center;
}

sim_entity sim_entity_make(uint32_t index, uint16_t generation)
{
	assert(index < SIM_MAX_ENTITIES);
	return (sim_entity){ ((uint32_t)generation << k_generation_shift) | index };
}

uint32_t sim_entity_index(sim_entity entity)
{
	return entity.bits & k_index_mask;
}

uint16_t sim_entity_generation(sim_entity entity)
{
	return (uint16_t)(entity.bits >> k_generation_shift);
}

bool sim_entity_alive(const sim_state *state, sim_entity entity)
{
	const uint32_t index = sim_entity_index(entity);
	if (index >= SIM_MAX_ENTITIES) {
		return false;
	}
	return (bool)(state->entities.alive[index] && state->entities.generation[index] == sim_entity_generation(entity));
}

uint8_t sim_entity_owner(const sim_state *state, sim_entity entity)
{
	assert(sim_entity_alive(state, entity));
	return state->entities.owner[sim_entity_index(entity)];
}

sim_move_state sim_entity_move_state(const sim_state *state, sim_entity entity)
{
	assert(sim_entity_alive(state, entity));
	return (sim_move_state)state->entities.move_state[sim_entity_index(entity)];
}

sim_position sim_entity_position(const sim_state *state, sim_entity entity)
{
	assert(sim_entity_alive(state, entity));
	const uint32_t index = sim_entity_index(entity);
	return (sim_position){ state->entities.x[index], state->entities.y[index] };
}

static int32_t tile_of(core_fx coordinate)
{
	assert(coordinate >= 0);
	return coordinate / CORE_FX_ONE;
}

sim_tile sim_entity_tile(const sim_state *state, sim_entity entity)
{
	const sim_position position = sim_entity_position(state, entity);
	return (sim_tile){ tile_of(position.x), tile_of(position.y) };
}

uint32_t sim_tick(const sim_state *state)
{
	return state->tick;
}

uint32_t sim_live_count(const sim_state *state)
{
	return SIM_MAX_ENTITIES - state->entities.free_count;
}

void sim_snapshot_take(const sim_state *state, sim_snapshot *out)
{
	const sim_entities *entities = &state->entities;
	out->tick = state->tick;
	out->count = 0;
	for (uint32_t i = 0; i < SIM_MAX_ENTITIES; i++) {
		if (!entities->alive[i]) {
			continue;
		}
		const uint32_t n = out->count;
		out->entity[n] = sim_entity_make(i, entities->generation[i]);
		out->serial[n] = entities->serial[i];
		out->owner[n] = entities->owner[i];
		out->unit_type[n] = entities->unit_type[i];
		out->x[n] = entities->x[i];
		out->y[n] = entities->y[i];
		out->heading[n] = entities->heading[i];
		out->move_state[n] = entities->move_state[i];
		out->count++;
	}
}

sim_entity sim_entity_by_serial(const sim_state *state, uint32_t serial)
{
	const sim_entities *entities = &state->entities;
	for (uint32_t i = 0; i < SIM_MAX_ENTITIES; i++) {
		if (entities->alive[i] && entities->serial[i] == serial) {
			return sim_entity_make(i, entities->generation[i]);
		}
	}
	return SIM_NO_ENTITY;
}

static uint8_t cheapest_passable(const uint8_t *cost, int32_t tiles)
{
	uint8_t cheapest = SIM_IMPASSABLE;
	for (int32_t i = 0; i < tiles; i++) {
		if (cost[i] != SIM_IMPASSABLE && (cheapest == SIM_IMPASSABLE || cost[i] < cheapest)) {
			cheapest = cost[i];
		}
	}
	return cheapest;
}

static bool crossable(const sim_map *map, const uint8_t *cost, int32_t x, int32_t y)
{
	const bool on_map = (bool)(x >= 0 && y >= 0 && x < map->width && y < map->height);
	return (bool)(on_map && cost[(y * map->width) + x] != SIM_IMPASSABLE);
}

static uint32_t fill_region(sim_state *state, int32_t movement, int32_t first, uint16_t id, uint16_t *pending)
{
	const sim_map *map = &state->map;
	const uint8_t *cost = state->cost[movement];
	uint16_t *region = state->region[movement];
	region[first] = id;
	pending[0] = (uint16_t)first;
	int32_t pending_count = 1;
	uint32_t tiles = 1;
	while (pending_count > 0) {
		pending_count--;
		const int32_t x = pending[pending_count] % map->width;
		const int32_t y = pending[pending_count] / map->width;
		for (int32_t side = 0; side < SIDES; side++) {
			const int32_t to_x = x + k_side_x[side];
			const int32_t to_y = y + k_side_y[side];
			if (!crossable(map, cost, to_x, to_y)) {
				continue;
			}
			const int32_t next = (to_y * map->width) + to_x;
			if (region[next] != SIM_NO_REGION) {
				continue;
			}
			region[next] = id;
			pending[pending_count] = (uint16_t)next;
			pending_count++;
			tiles++;
		}
	}
	return tiles;
}

static void label_regions(sim_state *state, int32_t movement, uint16_t *pending)
{
	const int32_t tiles = state->map.width * state->map.height;
	for (int32_t i = 0; i < tiles; i++) {
		if (state->cost[movement][i] == SIM_IMPASSABLE || state->region[movement][i] != SIM_NO_REGION) {
			continue;
		}
		assert(state->region_count[movement] < SIM_MAX_REGIONS);
		state->region_count[movement]++;
		const uint16_t id = state->region_count[movement];
		state->region_tiles[movement][id] = fill_region(state, movement, i, id, pending);
	}
}

static void load_map(sim_state *state, const sim_map *map, const sim_terrain *terrain)
{
	assert(map->width >= 1 && map->width <= SIM_MAX_MAP_SIDE && map->height >= 1 && map->height <= SIM_MAX_MAP_SIDE);
	state->map.width = map->width;
	state->map.height = map->height;
	const int32_t tiles = map->width * map->height;
	for (int32_t i = 0; i < tiles; i++) {
		const uint8_t kind = map->terrain[i];
		assert(kind < terrain->count);
		state->map.terrain[i] = kind;
		for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
			state->cost[m][i] = terrain->cost[m][kind];
		}
	}
	uint16_t pending[SIM_MAX_MAP_TILES];
	for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
		state->min_cost[m] = cheapest_passable(state->cost[m], tiles);
		label_regions(state, m, pending);
	}
}

static void load_unit_types(sim_state *state, const sim_units *units)
{
	assert(units->count <= SIM_MAX_UNIT_TYPES);
	state->unit_type_count = units->count;
	for (uint32_t i = 0; i < units->count; i++) {
		state->unit_type[i] = units->type[i];
	}
}

void sim_init(sim_state *state, const sim_match *match)
{
	assert(match->player_count >= 1 && match->player_count <= SIM_MAX_PLAYERS);
	memset(state, 0, sizeof *state);
	load_map(state, match->map, match->terrain);
	load_unit_types(state, match->units);
	core_rng_seed(&state->rng, match->seed, k_rng_stream);
	state->player_count = match->player_count;
	state->cheats = match->cheats;
	state->next_serial = SIM_FIRST_SERIAL;
	sim_entities *entities = &state->entities;
	for (uint32_t i = 0; i < SIM_MAX_ENTITIES; i++) {
		entities->generation[i] = FIRST_GENERATION;
		entities->free_list[i] = (uint16_t)(SIM_MAX_ENTITIES - 1 - i);
	}
	entities->free_count = SIM_MAX_ENTITIES;
}

static bool owned_by(const sim_state *state, sim_entity entity, uint8_t player)
{
	return (bool)(sim_entity_alive(state, entity) && state->entities.owner[sim_entity_index(entity)] == player);
}

static void clear_order(sim_entities *entities, uint32_t index)
{
	entities->move_state[index] = SIM_MOVE_IDLE;
	entities->path_next[index] = 0;
	entities->path_len[index] = 0;
	entities->path_cut_off[index] = false;
}

static sim_movement movement_of(const sim_state *state, uint8_t unit_type)
{
	return (sim_movement)state->unit_type[unit_type].movement;
}

static bool passable(const sim_state *state, sim_movement movement, sim_tile tile)
{
	return state->cost[movement][(tile.y * state->map.width) + tile.x] != SIM_IMPASSABLE;
}

static bool spawn(sim_state *state, const sim_command *command)
{
	sim_entities *entities = &state->entities;
	assert(command->target_x < state->map.width && command->target_y < state->map.height);
	assert(command->unit_type < state->unit_type_count);
	const sim_tile tile = { command->target_x, command->target_y };
	if (!state->cheats || entities->free_count == 0 || !passable(state, movement_of(state, command->unit_type), tile)) {
		return false;
	}
	entities->free_count--;
	const uint16_t index = entities->free_list[entities->free_count];
	entities->x[index] = tile_center(command->target_x);
	entities->y[index] = tile_center(command->target_y);
	entities->heading[index] = 0;
	clear_order(entities, index);
	entities->alive[index] = true;
	entities->owner[index] = command->player;
	entities->unit_type[index] = command->unit_type;
	entities->serial[index] = state->next_serial;
	state->next_serial++;
	return true;
}

static bool stop(sim_state *state, const sim_command *command)
{
	bool applied = false;
	for (uint32_t i = 0; i < command->entity_count; i++) {
		const sim_entity entity = command->entities[i];
		if (!owned_by(state, entity, command->player)) {
			continue;
		}
		clear_order(&state->entities, sim_entity_index(entity));
		applied = true;
	}
	return applied;
}

typedef struct claims {
	uint32_t count;
	sim_tile tile[SIM_COMMAND_MAX_ENTITIES];
} claims;

typedef struct octant {
	sim_tile out;
	sim_tile along;
} octant;

static const octant k_octants_clockwise_from_north[RING_OCTANTS] = {
	{ .out = { 0, -1 }, .along = { 1, 0 } },
	{ .out = { 1, 0 }, .along = { 0, -1 } },
	{ .out = { 1, 0 }, .along = { 0, 1 } },
	{ .out = { 0, 1 }, .along = { 1, 0 } },
	{ .out = { 0, 1 }, .along = { -1, 0 } },
	{ .out = { -1, 0 }, .along = { 0, 1 } },
	{ .out = { -1, 0 }, .along = { 0, -1 } },
	{ .out = { 0, -1 }, .along = { -1, 0 } },
};

typedef struct ground {
	const sim_map *map;
	const uint16_t *region;
	uint16_t home;
	uint32_t home_tiles;
} ground;

static ground ground_of(const sim_state *state, uint32_t index)
{
	const sim_entities *entities = &state->entities;
	const sim_movement movement = movement_of(state, entities->unit_type[index]);
	const int32_t tile = (tile_of(entities->y[index]) * state->map.width) + tile_of(entities->x[index]);
	const uint16_t home = state->region[movement][tile];
	assert(home != SIM_NO_REGION);
	return (ground){ &state->map, state->region[movement], home, state->region_tiles[movement][home] };
}

static bool at_home(const ground *g, sim_tile tile)
{
	return g->region[(tile.y * g->map->width) + tile.x] == g->home;
}

static bool claimed(const claims *taken, sim_tile tile)
{
	for (uint32_t i = 0; i < taken->count; i++) {
		if (taken->tile[i].x == tile.x && taken->tile[i].y == tile.y) {
			return true;
		}
	}
	return false;
}

static bool home_is_full(const ground *g, const claims *taken)
{
	uint32_t claimed_at_home = 0;
	for (uint32_t i = 0; i < taken->count; i++) {
		claimed_at_home += at_home(g, taken->tile[i]) ? 1U : 0U;
	}
	return claimed_at_home == g->home_tiles;
}

static bool free_for(const ground *g, const claims *taken, sim_tile tile)
{
	const bool on_map = (bool)(tile.x >= 0 && tile.y >= 0 && tile.x < g->map->width && tile.y < g->map->height);
	return (bool)(on_map && at_home(g, tile) && !claimed(taken, tile));
}

static bool free_in_ring(const ground *g, const claims *taken, sim_tile target, int32_t ring, sim_tile *found)
{
	for (int32_t step = 0; step <= ring; step++) {
		for (int32_t o = 0; o < RING_OCTANTS; o++) {
			const octant *q = &k_octants_clockwise_from_north[o];
			const sim_tile tile = {
				target.x + (q->out.x * ring) + (q->along.x * step),
				target.y + (q->out.y * ring) + (q->along.y * step),
			};
			if (free_for(g, taken, tile)) {
				*found = tile;
				return true;
			}
		}
	}
	return false;
}

static bool free_tile_near(const ground *g, const claims *taken, sim_tile target, sim_tile *found)
{
	if (home_is_full(g, taken)) {
		return false;
	}
	if (free_for(g, taken, target)) {
		*found = target;
		return true;
	}
	const int32_t rings = g->map->width > g->map->height ? g->map->width : g->map->height;
	for (int32_t ring = 1; ring < rings; ring++) {
		if (free_in_ring(g, taken, target, ring, found)) {
			return true;
		}
	}
	assert(false);
	return false;
}

static sim_tile claim_goal(const sim_state *state, uint32_t index, claims *taken, sim_tile target)
{
	const ground g = ground_of(state, index);
	sim_tile goal = target;
	if (!free_tile_near(&g, taken, target, &goal)) {
		return target;
	}
	taken->tile[taken->count] = goal;
	taken->count++;
	return goal;
}

static bool move(sim_state *state, const sim_command *command)
{
	sim_entities *entities = &state->entities;
	assert(command->target_x < state->map.width && command->target_y < state->map.height);
	const sim_tile target = { command->target_x, command->target_y };
	claims taken = { .count = 0 };
	bool applied = false;
	for (uint32_t i = 0; i < command->entity_count; i++) {
		const sim_entity entity = command->entities[i];
		if (!owned_by(state, entity, command->player)) {
			continue;
		}
		const uint32_t index = sim_entity_index(entity);
		const sim_tile goal = claim_goal(state, index, &taken, target);
		clear_order(entities, index);
		entities->move_state[index] = SIM_MOVE_TURNING;
		entities->goal_x[index] = (uint8_t)goal.x;
		entities->goal_y[index] = (uint8_t)goal.y;
		applied = true;
	}
	return applied;
}

static void free_slot(sim_entities *entities, uint32_t index)
{
	entities->alive[index] = false;
	entities->generation[index] = next_generation(entities->generation[index]);
	entities->free_list[entities->free_count] = (uint16_t)index;
	entities->free_count++;
}

static bool destroy(sim_state *state, const sim_command *command)
{
	if (!state->cheats) {
		return false;
	}
	bool applied = false;
	for (uint32_t i = 0; i < command->entity_count; i++) {
		const sim_entity entity = command->entities[i];
		if (!owned_by(state, entity, command->player)) {
			continue;
		}
		free_slot(&state->entities, sim_entity_index(entity));
		applied = true;
	}
	return applied;
}

static bool apply(sim_state *state, const sim_command *command)
{
	assert(command->player < state->player_count);
	assert(command->entity_count <= SIM_COMMAND_MAX_ENTITIES);
	switch ((sim_command_kind)command->kind) {
	case SIM_CMD_SPAWN:
		return spawn(state, command);
	case SIM_CMD_STOP:
		return stop(state, command);
	case SIM_CMD_DESTROY:
		return destroy(state, command);
	case SIM_CMD_MOVE:
		return move(state, command);
	case SIM_CMD_COUNT:
		break;
	}
	assert(false);
	return false;
}

static void plan(sim_state *state, uint32_t index)
{
	sim_entities *entities = &state->entities;
	const sim_tile from = { tile_of(entities->x[index]), tile_of(entities->y[index]) };
	const sim_tile to = { entities->goal_x[index], entities->goal_y[index] };
	const sim_movement movement = movement_of(state, entities->unit_type[index]);
	sim_tile waypoints[SIM_PATH_MAX];
	const sim_path_found found = sim_path_find(state, movement, from, to, waypoints, SIM_PATH_MAX);
	if (found.len == 0) {
		clear_order(entities, index);
		return;
	}
	for (int32_t k = 0; k < found.len; k++) {
		entities->path_x[index][k] = (uint8_t)waypoints[k].x;
		entities->path_y[index][k] = (uint8_t)waypoints[k].y;
	}
	entities->path_next[index] = 0;
	entities->path_len[index] = (uint16_t)found.len;
	entities->path_cut_off[index] = found.cut_off;
}

static int32_t magnitude(int32_t value)
{
	return value < 0 ? -value : value;
}

static int32_t at_most(int32_t turn, int32_t limit)
{
	if (turn > limit) {
		return limit;
	}
	if (turn < -limit) {
		return -limit;
	}
	return turn;
}

static void arrive(sim_entities *entities, uint32_t index, core_fx x, core_fx y)
{
	entities->x[index] = x;
	entities->y[index] = y;
	entities->path_next[index]++;
	if (entities->path_next[index] == entities->path_len[index] && !entities->path_cut_off[index]) {
		clear_order(entities, index);
	}
}

static void drive(sim_state *state, uint32_t index)
{
	sim_entities *entities = &state->entities;
	const sim_unit_type *type = &state->unit_type[entities->unit_type[index]];
	const uint16_t next = entities->path_next[index];
	assert(next < entities->path_len[index]);
	const core_fx to_x = tile_center(entities->path_x[index][next]);
	const core_fx to_y = tile_center(entities->path_y[index][next]);
	const core_fx dx = to_x - entities->x[index];
	const core_fx dy = to_y - entities->y[index];
	const int32_t off = core_angle_delta(entities->heading[index], core_fx_angle_of(dx, dy));
	const int32_t turn = at_most(off, type->turn_per_tick);
	entities->heading[index] = (core_angle)(entities->heading[index] + turn);
	if (magnitude(off - turn) > DRIVE_ARC) {
		entities->move_state[index] = SIM_MOVE_TURNING;
		return;
	}
	entities->move_state[index] = SIM_MOVE_MOVING;
	const core_fx distance = core_fx_length(dx, dy);
	if (distance <= type->tiles_per_tick) {
		arrive(entities, index, to_x, to_y);
		return;
	}
	entities->x[index] += core_fx_mul_div(dx, type->tiles_per_tick, distance);
	entities->y[index] += core_fx_mul_div(dy, type->tiles_per_tick, distance);
}

static void update_units(sim_state *state)
{
	const sim_entities *entities = &state->entities;
	for (uint32_t i = 0; i < SIM_MAX_ENTITIES; i++) {
		if (!entities->alive[i] || entities->move_state[i] == SIM_MOVE_IDLE) {
			continue;
		}
		if (entities->path_next[i] == entities->path_len[i]) {
			plan(state, i);
		}
		if (entities->move_state[i] != SIM_MOVE_IDLE) {
			drive(state, i);
		}
	}
}

void sim_step(sim_state *state, const sim_command_list *commands)
{
	assert(commands->count <= SIM_MAX_COMMANDS);
	for (uint32_t i = 0; i < commands->count; i++) {
		if (!apply(state, &commands->commands[i])) {
			state->rejected_commands++;
		}
	}
	update_units(state);
	state->tick++;
}

static uint64_t hash_le(uint64_t hash, uint64_t value, size_t bytes)
{
	for (size_t i = 0; i < bytes; i++) {
		hash ^= (value >> (i * k_byte_bits)) & k_byte_mask;
		hash *= k_fnv_prime;
	}
	return hash;
}

static uint64_t hash_bool(uint64_t hash, bool value)
{
	return hash_le(hash, value ? 1U : 0U, sizeof(uint8_t));
}

static uint64_t hash_bytes(uint64_t hash, const uint8_t *bytes, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		hash = hash_le(hash, bytes[i], sizeof bytes[i]);
	}
	return hash;
}

static uint64_t hash_u16s(uint64_t hash, const uint16_t *values, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		hash = hash_le(hash, values[i], sizeof values[i]);
	}
	return hash;
}

static uint64_t hash_u32s(uint64_t hash, const uint32_t *values, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		hash = hash_le(hash, values[i], sizeof values[i]);
	}
	return hash;
}

static uint64_t hash_entities(uint64_t hash, const sim_entities *e)
{
	for (uint32_t i = 0; i < SIM_MAX_ENTITIES; i++) {
		hash = hash_le(hash, (uint32_t)e->x[i], sizeof e->x[i]);
		hash = hash_le(hash, (uint32_t)e->y[i], sizeof e->y[i]);
		hash = hash_le(hash, e->heading[i], sizeof e->heading[i]);
		hash = hash_le(hash, e->move_state[i], sizeof e->move_state[i]);
		hash = hash_le(hash, e->path_next[i], sizeof e->path_next[i]);
		hash = hash_le(hash, e->path_len[i], sizeof e->path_len[i]);
		hash = hash_bool(hash, e->path_cut_off[i]);
		hash = hash_le(hash, e->goal_x[i], sizeof e->goal_x[i]);
		hash = hash_le(hash, e->goal_y[i], sizeof e->goal_y[i]);
		hash = hash_le(hash, e->generation[i], sizeof e->generation[i]);
		hash = hash_bool(hash, e->alive[i]);
		hash = hash_le(hash, e->owner[i], sizeof e->owner[i]);
		hash = hash_le(hash, e->unit_type[i], sizeof e->unit_type[i]);
		hash = hash_le(hash, e->serial[i], sizeof e->serial[i]);
		hash = hash_le(hash, e->free_list[i], sizeof e->free_list[i]);
		hash = hash_bytes(hash, e->path_x[i], sizeof e->path_x[i]);
		hash = hash_bytes(hash, e->path_y[i], sizeof e->path_y[i]);
	}
	return hash_le(hash, e->free_count, sizeof e->free_count);
}

static uint64_t hash_world(uint64_t hash, const sim_state *state)
{
	hash = hash_le(hash, state->map.width, sizeof state->map.width);
	hash = hash_le(hash, state->map.height, sizeof state->map.height);
	const size_t tiles = (size_t)state->map.width * state->map.height;
	hash = hash_bytes(hash, state->map.terrain, tiles);
	for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
		hash = hash_bytes(hash, state->cost[m], tiles);
	}
	hash = hash_bytes(hash, state->min_cost, sizeof state->min_cost);
	for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
		hash = hash_u16s(hash, state->region[m], tiles);
		hash = hash_le(hash, state->region_count[m], sizeof state->region_count[m]);
		hash = hash_u32s(hash, state->region_tiles[m], (size_t)state->region_count[m] + 1U);
	}
	hash = hash_le(hash, state->unit_type_count, sizeof state->unit_type_count);
	for (uint32_t i = 0; i < SIM_MAX_UNIT_TYPES; i++) {
		const sim_unit_type *type = &state->unit_type[i];
		hash = hash_le(hash, (uint32_t)type->tiles_per_tick, sizeof type->tiles_per_tick);
		hash = hash_le(hash, type->turn_per_tick, sizeof type->turn_per_tick);
		hash = hash_le(hash, type->movement, sizeof type->movement);
	}
	return hash;
}

uint64_t sim_hash(const sim_state *state)
{
	uint64_t hash = k_fnv_offset_basis;
	hash = hash_le(hash, state->tick, sizeof state->tick);
	hash = hash_le(hash, state->rng.state, sizeof state->rng.state);
	hash = hash_le(hash, state->rng.inc, sizeof state->rng.inc);
	hash = hash_le(hash, state->player_count, sizeof state->player_count);
	hash = hash_bool(hash, state->cheats);
	hash = hash_le(hash, state->next_serial, sizeof state->next_serial);
	hash = hash_le(hash, state->rejected_commands, sizeof state->rejected_commands);
	hash = hash_entities(hash, &state->entities);
	return hash_world(hash, state);
}

static_assert(sizeof(sim_unit_type) == HASHED_UNIT_TYPE_SIZE, "a new unit type field needs a line in sim_tables_hash");
static_assert(sizeof(sim_terrain) == HASHED_TERRAIN_SIZE, "a new terrain field needs a line in sim_tables_hash");

static uint64_t hash_name(uint64_t hash, core_str name)
{
	hash = hash_le(hash, (uint32_t)name.len, sizeof(uint32_t));
	return hash_bytes(hash, (const uint8_t *)name.ptr, (size_t)name.len);
}

uint64_t sim_tables_hash(const sim_terrain *terrain, const sim_units *units)
{
	uint64_t hash = k_fnv_offset_basis;
	hash = hash_le(hash, terrain->count, sizeof terrain->count);
	for (uint32_t t = 0; t < terrain->count; t++) {
		hash = hash_name(hash, terrain->name[t]);
		for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
			hash = hash_le(hash, terrain->cost[m][t], sizeof terrain->cost[m][t]);
		}
	}
	hash = hash_le(hash, units->count, sizeof units->count);
	for (uint32_t i = 0; i < units->count; i++) {
		const sim_unit_type *type = &units->type[i];
		hash = hash_name(hash, units->name[i]);
		hash = hash_le(hash, (uint32_t)type->tiles_per_tick, sizeof type->tiles_per_tick);
		hash = hash_le(hash, type->turn_per_tick, sizeof type->turn_per_tick);
		hash = hash_le(hash, type->movement, sizeof type->movement);
	}
	return hash;
}
