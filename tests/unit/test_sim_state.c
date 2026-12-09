#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/fx.h"
#include "ot_test.h"
#include "sim/sim.h"

enum {
	WEST = 0,
	EAST = 1,
	PLAYERS = 2,
	TILE_X = 10,
	TILE_Y = 12,
	UNIT_TYPE = 2,
	WHEELED_TYPE = 1,
	LIVE_SLOT = 1,
	DEAD_SLOT = SIM_MAX_ENTITIES - 1,
	TICKS = 3,
	GARBAGE = 0xA5,
	OTHER_GARBAGE = 0x5A,
	HALF_TILE = CORE_FX_ONE / 2,
	SECOND_SLOT = 1,
	THIRD_SLOT = 2,
	THIRD_SPAWN = 2,
	RESPAWN = 3,
	SECOND_TILE_X = 20,
	SECOND_TILE_Y = 22,
	THIRD_TILE_X = 30,
	THIRD_TILE_Y = 32,
	RESPAWN_TILE_X = 40,
	RESPAWN_TILE_Y = 42,
	NORTH = 0,
	MAP_WIDTH = 48,
	MAP_HEIGHT = 44,
	TERRAINS = 3,
	TERRAIN_SHIFT_PER_ROW = 2,
	UNIT_TYPES = 3,
	LAST_MAP_TILE = (MAP_WIDTH * MAP_HEIGHT) - 1,
	LAST_UNIT_TYPE = SIM_MAX_UNIT_TYPES - 1,
	WHEELED_REGIONS = (MAP_WIDTH / TERRAINS) * MAP_HEIGHT,
	GRASS = 0,
	MUD = 1,
	WATER = 2,
	SMALL_WIDTH = 4,
	SMALL_HEIGHT = 2,
	SMALL_TILES = SMALL_WIDTH * SMALL_HEIGHT,
	SMALL_REGIONS = 2,
	STAIR_TOP_X = 8,
	STAIR_TOP_Y = 10,
	DRIVE_TICKS = 9,
	COAST_TICKS = 10,
};

static const uint64_t k_seed = 0x0123456789ABCDEFULL;
static const uint64_t k_script_hash = 0x9a7b29e5d251d266ULL;

static const sim_terrain k_terrain = {
	.count = TERRAINS,
	.cost = { { 1, 3, SIM_IMPASSABLE }, { 2, SIM_IMPASSABLE, SIM_IMPASSABLE }, { 1, 4, SIM_IMPASSABLE } },
};
static const sim_units k_units = {
	.count = UNIT_TYPES,
	.type = {
		{ 4915, 410, SIM_MOVEMENT_TRACKED },
		{ 8192, 1024, SIM_MOVEMENT_WHEELED },
		{ 2048, 2048, SIM_MOVEMENT_FOOT },
	},
};

static const sim_map *test_map(void)
{
	static sim_map map = { .width = MAP_WIDTH, .height = MAP_HEIGHT };
	for (int32_t y = 0; y < MAP_HEIGHT; y++) {
		for (int32_t x = 0; x < MAP_WIDTH; x++) {
			map.terrain[(y * MAP_WIDTH) + x] = (uint8_t)((x + (TERRAIN_SHIFT_PER_ROW * y)) % TERRAINS);
		}
	}
	return &map;
}

static void init(sim_state *state, bool cheats)
{
	const sim_match match = {
		.seed = k_seed,
		.player_count = PLAYERS,
		.cheats = cheats,
		.map = test_map(),
		.terrain = &k_terrain,
		.units = &k_units,
	};
	sim_init(state, &match);
}

static sim_command spawn_at(uint8_t player, uint8_t tile_x, uint8_t tile_y)
{
	return (sim_command){
		.player = player,
		.kind = SIM_CMD_SPAWN,
		.target_x = tile_x,
		.target_y = tile_y,
		.unit_type = UNIT_TYPE,
	};
}

static sim_command spawn(uint8_t player)
{
	return spawn_at(player, TILE_X, TILE_Y);
}

static sim_command order(sim_command_kind kind, uint8_t player, const sim_entity *entities, size_t count)
{
	sim_command command = { .player = player, .kind = (uint8_t)kind, .entity_count = (uint8_t)count };
	memcpy(command.entities, entities, count * sizeof *entities);
	return command;
}

static sim_command move_to(uint8_t player, sim_entity unit, uint8_t tile_x, uint8_t tile_y)
{
	sim_command command = order(SIM_CMD_MOVE, player, &unit, 1);
	command.target_x = tile_x;
	command.target_y = tile_y;
	return command;
}

static void step(sim_state *state, const sim_command *commands, size_t count)
{
	sim_command_list list = { .count = (uint32_t)count };
	memcpy(list.commands, commands, count * sizeof *commands);
	sim_step(state, &list);
}

static void step_one(sim_state *state, sim_command command)
{
	step(state, &command, 1);
}

static void idle_steps(sim_state *state, uint32_t ticks)
{
	static const sim_command_list k_none = { .count = 0 };
	for (uint32_t i = 0; i < ticks; i++) {
		sim_step(state, &k_none);
	}
}

static void spawn_many(sim_state *state, uint8_t player, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		step_one(state, spawn(player));
	}
}

static sim_entity by_serial(const sim_state *state, uint32_t nth)
{
	return sim_entity_by_serial(state, SIM_FIRST_SERIAL + nth);
}

static bool live_at(const sim_state *state, uint32_t nth, uint32_t index)
{
	const sim_entity entity = by_serial(state, nth);
	return (bool)(sim_entity_alive(state, entity) && sim_entity_index(entity) == index);
}

static bool reuses_slot(const sim_state *state, sim_entity fresh, sim_entity stale)
{
	return (bool)(sim_entity_alive(state, fresh) && !sim_entity_alive(state, stale) &&
		sim_entity_index(fresh) == sim_entity_index(stale) && fresh.bits != stale.bits);
}

static int test_spawns_hand_out_ascending_indices_and_serials(void)
{
	static sim_state state;
	init(&state, true);
	const sim_command spawns[] = { spawn(WEST), spawn(EAST), spawn(WEST) };
	step(&state, spawns, OT_TEST_COUNT(spawns));
	for (uint32_t i = 0; i < OT_TEST_COUNT(spawns); i++) {
		OT_EXPECT(live_at(&state, i, i));
	}
	OT_EXPECT(by_serial(&state, OT_TEST_COUNT(spawns)).bits == SIM_NO_ENTITY.bits);
	OT_EXPECT(!sim_entity_alive(&state, SIM_NO_ENTITY));
	OT_EXPECT_EQ_I64(state.rejected_commands, 0);
	return 0;
}

static int test_a_spawned_unit_is_idle_and_belongs_to_its_player(void)
{
	static sim_state state;
	init(&state, true);
	const sim_command spawns[] = { spawn(WEST), spawn(EAST) };
	step(&state, spawns, OT_TEST_COUNT(spawns));
	for (uint32_t i = 0; i < OT_TEST_COUNT(spawns); i++) {
		const sim_entity unit = by_serial(&state, i);
		OT_EXPECT_EQ_I64(sim_entity_owner(&state, unit), spawns[i].player);
		OT_EXPECT_EQ_I64(sim_entity_move_state(&state, unit), SIM_MOVE_IDLE);
	}
	return 0;
}

static int test_a_destroyed_slot_is_reused_last_in_first_out_with_a_new_generation(void)
{
	static sim_state state;
	init(&state, true);
	const sim_command spawns[] = { spawn(WEST), spawn(WEST) };
	step(&state, spawns, OT_TEST_COUNT(spawns));
	const sim_entity old[] = { by_serial(&state, 0), by_serial(&state, 1) };
	step_one(&state, order(SIM_CMD_DESTROY, WEST, old, OT_TEST_COUNT(old)));
	step(&state, spawns, OT_TEST_COUNT(spawns));
	for (uint32_t i = 0; i < OT_TEST_COUNT(old); i++) {
		const sim_entity stale = old[OT_TEST_COUNT(old) - 1 - i];
		OT_EXPECT(reuses_slot(&state, by_serial(&state, (uint32_t)OT_TEST_COUNT(old) + i), stale));
	}
	OT_EXPECT_EQ_I64(state.rejected_commands, 0);
	return 0;
}

static sim_entity destroy_and_respawn(sim_state *state, sim_entity unit, uint32_t nth)
{
	step_one(state, order(SIM_CMD_DESTROY, WEST, &unit, 1));
	step_one(state, spawn(WEST));
	return by_serial(state, nth);
}

static int test_a_generation_wraps_past_zero(void)
{
	static sim_state state;
	init(&state, true);
	step_one(&state, spawn(WEST));
	sim_entity last = by_serial(&state, 0);
	for (uint32_t nth = 1; nth < UINT16_MAX; nth++) {
		last = destroy_and_respawn(&state, last, nth);
	}
	const sim_entity wrapped = destroy_and_respawn(&state, last, UINT16_MAX);
	OT_EXPECT(reuses_slot(&state, wrapped, last));
	OT_EXPECT(wrapped.bits != SIM_NO_ENTITY.bits);
	return 0;
}

static int test_a_full_pool_rejects_a_spawn(void)
{
	static sim_state state;
	init(&state, true);
	spawn_many(&state, WEST, SIM_MAX_ENTITIES);
	OT_EXPECT(sim_entity_alive(&state, by_serial(&state, SIM_MAX_ENTITIES - 1)));
	OT_EXPECT_EQ_I64(state.rejected_commands, 0);
	step_one(&state, spawn(WEST));
	OT_EXPECT(by_serial(&state, SIM_MAX_ENTITIES).bits == SIM_NO_ENTITY.bits);
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	return 0;
}

static int test_the_first_of_two_spawns_racing_for_the_last_slot_wins(void)
{
	static sim_state state;
	init(&state, true);
	spawn_many(&state, WEST, SIM_MAX_ENTITIES - 1);
	const sim_command race[] = { spawn(EAST), spawn(WEST) };
	step(&state, race, OT_TEST_COUNT(race));
	const sim_entity winner = by_serial(&state, SIM_MAX_ENTITIES - 1);
	OT_EXPECT(sim_entity_alive(&state, winner));
	OT_EXPECT_EQ_I64(sim_entity_owner(&state, winner), EAST);
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	return 0;
}

static int test_spawn_needs_cheats(void)
{
	static sim_state state;
	init(&state, false);
	step_one(&state, spawn(WEST));
	OT_EXPECT(by_serial(&state, 0).bits == SIM_NO_ENTITY.bits);
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	return 0;
}

static int test_a_spawn_needs_a_tile_its_unit_type_can_cross(void)
{
	static sim_state state;
	init(&state, true);
	sim_command wheeled = spawn(WEST);
	wheeled.unit_type = WHEELED_TYPE;
	step_one(&state, wheeled);
	OT_EXPECT(by_serial(&state, 0).bits == SIM_NO_ENTITY.bits);
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	step_one(&state, spawn(WEST));
	OT_EXPECT(sim_entity_alive(&state, by_serial(&state, 0)));
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	return 0;
}

static int orders_skip_stale_handles_and_other_players_units(sim_command_kind kind)
{
	static sim_state state;
	init(&state, true);
	const sim_command spawns[] = { spawn(WEST), spawn(EAST), spawn(WEST) };
	step(&state, spawns, OT_TEST_COUNT(spawns));
	const sim_entity west = by_serial(&state, 0);
	const sim_entity east = by_serial(&state, 1);
	const sim_entity stale = by_serial(&state, 2);
	step_one(&state, order(SIM_CMD_DESTROY, WEST, &stale, 1));
	step_one(&state, spawn(WEST));
	const sim_entity skipped[] = { east, stale, { UINT32_MAX }, SIM_NO_ENTITY };
	for (uint32_t i = 0; i < OT_TEST_COUNT(skipped); i++) {
		step_one(&state, order(kind, WEST, &skipped[i], 1));
		OT_EXPECT_EQ_I64(state.rejected_commands, i + 1);
	}
	const sim_entity mixed[] = { east, stale, west };
	step_one(&state, order(kind, WEST, mixed, OT_TEST_COUNT(mixed)));
	OT_EXPECT_EQ_I64(state.rejected_commands, OT_TEST_COUNT(skipped));
	return 0;
}

static int test_stop_skips_stale_handles_and_other_players_units(void)
{
	return orders_skip_stale_handles_and_other_players_units(SIM_CMD_STOP);
}

static int test_move_skips_stale_handles_and_other_players_units(void)
{
	return orders_skip_stale_handles_and_other_players_units(SIM_CMD_MOVE);
}

static int test_a_move_order_holds_until_a_stop(void)
{
	static sim_state state;
	static sim_snapshot snapshot;
	init(&state, true);
	step_one(&state, spawn(WEST));
	const sim_entity unit = by_serial(&state, 0);
	step_one(&state, move_to(WEST, unit, SECOND_TILE_X, SECOND_TILE_Y));
	OT_EXPECT_EQ_I64(sim_entity_move_state(&state, unit), SIM_MOVE_TURNING);
	sim_snapshot_take(&state, &snapshot);
	OT_EXPECT_EQ_I64(snapshot.move_state[0], SIM_MOVE_TURNING);
	step_one(&state, order(SIM_CMD_STOP, WEST, &unit, 1));
	OT_EXPECT_EQ_I64(sim_entity_move_state(&state, unit), SIM_MOVE_IDLE);
	return 0;
}

static int test_a_move_to_the_units_own_tile_leaves_it_idle(void)
{
	static sim_state state;
	init(&state, true);
	step_one(&state, spawn(WEST));
	const sim_entity unit = by_serial(&state, 0);
	step_one(&state, move_to(WEST, unit, TILE_X, TILE_Y));
	OT_EXPECT_EQ_I64(sim_entity_move_state(&state, unit), SIM_MOVE_IDLE);
	OT_EXPECT_EQ_I64(state.rejected_commands, 0);
	return 0;
}

static int test_destroy_skips_other_players_units(void)
{
	static sim_state state;
	init(&state, true);
	const sim_command spawns[] = { spawn(WEST), spawn(EAST) };
	step(&state, spawns, OT_TEST_COUNT(spawns));
	const sim_entity units[] = { by_serial(&state, 0), by_serial(&state, 1) };
	step_one(&state, order(SIM_CMD_DESTROY, EAST, units, OT_TEST_COUNT(units)));
	step_one(&state, order(SIM_CMD_DESTROY, EAST, units, OT_TEST_COUNT(units)));
	OT_EXPECT(sim_entity_alive(&state, units[0]));
	OT_EXPECT(!sim_entity_alive(&state, units[1]));
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	return 0;
}

static int test_each_step_advances_the_tick(void)
{
	static sim_state state;
	init(&state, false);
	for (uint32_t i = 0; i < TICKS; i++) {
		OT_EXPECT_EQ_I64(sim_tick(&state), i);
		step_one(&state, spawn(WEST));
	}
	const sim_command_list empty = { 0 };
	sim_step(&state, &empty);
	OT_EXPECT_EQ_I64(sim_tick(&state), TICKS + 1);
	return 0;
}

static int test_a_unit_stands_at_the_center_of_its_spawn_tile(void)
{
	static sim_state state;
	init(&state, true);
	step_one(&state, spawn(WEST));
	const sim_entity unit = by_serial(&state, 0);
	const sim_position position = sim_entity_position(&state, unit);
	OT_EXPECT_EQ_I64(position.x, (TILE_X * CORE_FX_ONE) + HALF_TILE);
	OT_EXPECT_EQ_I64(position.y, (TILE_Y * CORE_FX_ONE) + HALF_TILE);
	const sim_tile tile = sim_entity_tile(&state, unit);
	OT_EXPECT_EQ_I64(tile.x, TILE_X);
	OT_EXPECT_EQ_I64(tile.y, TILE_Y);
	return 0;
}

static void spawn_three_and_reuse_a_slot(sim_state *state)
{
	init(state, true);
	const sim_command spawns[] = {
		spawn(WEST),
		spawn_at(EAST, SECOND_TILE_X, SECOND_TILE_Y),
		spawn_at(WEST, THIRD_TILE_X, THIRD_TILE_Y),
	};
	step(state, spawns, OT_TEST_COUNT(spawns));
	const sim_entity first = by_serial(state, 0);
	const sim_entity second = by_serial(state, 1);
	step_one(state, order(SIM_CMD_DESTROY, WEST, &first, 1));
	step_one(state, order(SIM_CMD_DESTROY, EAST, &second, 1));
	step_one(state, spawn_at(EAST, RESPAWN_TILE_X, RESPAWN_TILE_Y));
}

typedef struct snapshot_row {
	uint32_t index;
	uint32_t nth;
} snapshot_row;

static const snapshot_row k_rows_after_reuse[] = {
	{ SECOND_SLOT, RESPAWN },
	{ THIRD_SLOT, THIRD_SPAWN },
};

static int test_the_live_count_follows_spawns_and_destroys(void)
{
	static sim_state state;
	spawn_three_and_reuse_a_slot(&state);
	OT_EXPECT_EQ_I64(sim_live_count(&state), OT_TEST_COUNT(k_rows_after_reuse));
	return 0;
}

static bool snapshot_has_row(const sim_snapshot *snapshot, uint32_t n, const sim_state *state, snapshot_row row)
{
	const sim_entity unit = by_serial(state, row.nth);
	const sim_position position = sim_entity_position(state, unit);
	return (bool)(snapshot->entity[n].bits == unit.bits && sim_entity_index(unit) == row.index &&
		snapshot->serial[n] == SIM_FIRST_SERIAL + row.nth && snapshot->owner[n] == sim_entity_owner(state, unit) &&
		snapshot->unit_type[n] == UNIT_TYPE && snapshot->x[n] == position.x && snapshot->y[n] == position.y &&
		snapshot->heading[n] == NORTH && (sim_move_state)snapshot->move_state[n] == sim_entity_move_state(state, unit));
}

static int test_a_snapshot_lists_live_entities_in_index_order(void)
{
	static sim_state state;
	spawn_three_and_reuse_a_slot(&state);
	static sim_snapshot snapshot;
	sim_snapshot_take(&state, &snapshot);
	OT_EXPECT_EQ_I64(snapshot.tick, sim_tick(&state));
	OT_EXPECT_EQ_I64(snapshot.count, OT_TEST_COUNT(k_rows_after_reuse));
	for (uint32_t n = 0; n < OT_TEST_COUNT(k_rows_after_reuse); n++) {
		OT_EXPECT(snapshot_has_row(&snapshot, n, &state, k_rows_after_reuse[n]));
	}
	return 0;
}

static void run_script(sim_state *state)
{
	init(state, true);
	const sim_command spawns[] = { spawn(WEST), spawn(EAST), spawn(WEST) };
	step(state, spawns, OT_TEST_COUNT(spawns));
	const sim_entity first = by_serial(state, 0);
	const sim_entity east = by_serial(state, 1);
	step_one(state, order(SIM_CMD_DESTROY, WEST, &first, 1));
	const sim_command later[] = {
		order(SIM_CMD_STOP, WEST, &east, 1),
		spawn(EAST),
		order(SIM_CMD_STOP, EAST, &east, 1),
	};
	step(state, later, OT_TEST_COUNT(later));
	const sim_entity third = by_serial(state, THIRD_SPAWN);
	const sim_entity respawned = by_serial(state, RESPAWN);
	const sim_command moves[] = {
		move_to(EAST, east, STAIR_TOP_X, STAIR_TOP_Y),
		move_to(EAST, respawned, STAIR_TOP_X, STAIR_TOP_Y),
		move_to(WEST, third, STAIR_TOP_X, STAIR_TOP_Y),
	};
	step(state, moves, OT_TEST_COUNT(moves));
	idle_steps(state, DRIVE_TICKS);
	const sim_command halts[] = {
		order(SIM_CMD_STOP, EAST, &east, 1),
		order(SIM_CMD_DESTROY, EAST, &respawned, 1),
	};
	step(state, halts, OT_TEST_COUNT(halts));
	idle_steps(state, COAST_TICKS);
}

static bool has_the_maps_costs(const sim_state *state, const sim_map *map)
{
	bool same = (bool)(state->map.width == map->width && state->map.height == map->height);
	for (int32_t i = 0; i < SIM_MAX_MAP_TILES; i++) {
		const bool on_map = (bool)(i < map->width * map->height);
		const uint8_t kind = on_map ? map->terrain[i] : 0;
		same = (bool)(same && state->map.terrain[i] == kind);
		for (int32_t m = 0; m < SIM_MOVEMENT_COUNT; m++) {
			same = (bool)(same && state->cost[m][i] == (on_map ? k_terrain.cost[m][kind] : SIM_IMPASSABLE));
		}
	}
	return same;
}

static bool has_the_unit_types(const sim_state *state)
{
	bool same = (bool)(state->unit_type_count == k_units.count);
	for (uint32_t i = 0; i < SIM_MAX_UNIT_TYPES; i++) {
		const sim_unit_type *a = &state->unit_type[i];
		const sim_unit_type *b = &k_units.type[i];
		same = (bool)(same && a->tiles_per_tick == b->tiles_per_tick && a->turn_per_tick == b->turn_per_tick &&
			a->movement == b->movement);
	}
	return same;
}

static int test_the_state_takes_its_map_cost_maps_and_unit_types_from_the_match(void)
{
	static sim_state state;
	memset(&state, GARBAGE, sizeof state);
	init(&state, false);
	OT_EXPECT(has_the_maps_costs(&state, test_map()));
	OT_EXPECT_EQ_I64(state.cost[SIM_MOVEMENT_WHEELED][MAP_WIDTH + 1], k_terrain.cost[SIM_MOVEMENT_WHEELED][0]);
	OT_EXPECT(has_the_unit_types(&state));
	return 0;
}

typedef struct region_case {
	sim_movement movement;
	uint16_t region[SMALL_TILES];
	uint32_t tiles[SMALL_REGIONS + 1];
} region_case;

static const region_case k_small_regions[] = {
	{ SIM_MOVEMENT_FOOT, { 1, 0, 2, 2, 0, 2, 2, 2 }, { 0, 1, 5 } },
	{ SIM_MOVEMENT_WHEELED, { 1, 0, 2, 0, 0, 2, 2, 2 }, { 0, 1, 4 } },
	{ SIM_MOVEMENT_TRACKED, { 1, 0, 2, 2, 0, 2, 2, 2 }, { 0, 1, 5 } },
};

static bool has_regions(const sim_state *state, const region_case *c)
{
	return (bool)(state->region_count[c->movement] == SMALL_REGIONS &&
		memcmp(state->region[c->movement], c->region, sizeof c->region) == 0 &&
		memcmp(state->region_tiles[c->movement], c->tiles, sizeof c->tiles) == 0);
}

static int test_each_class_splits_the_map_into_the_regions_it_can_drive_between(void)
{
	static sim_state state;
	static const sim_map k_map = {
		.width = SMALL_WIDTH,
		.height = SMALL_HEIGHT,
		.terrain = { GRASS, WATER, GRASS, MUD, WATER, GRASS, GRASS, GRASS },
	};
	const sim_match match = { .player_count = 1, .map = &k_map, .terrain = &k_terrain, .units = &k_units };
	memset(&state, GARBAGE, sizeof state);
	sim_init(&state, &match);
	for (size_t i = 0; i < OT_TEST_COUNT(k_small_regions); i++) {
		OT_EXPECT(has_regions(&state, &k_small_regions[i]));
	}
	return 0;
}

static int test_two_runs_from_different_memory_hash_the_same(void)
{
	static sim_state a;
	static sim_state b;
	memset(&a, GARBAGE, sizeof a);
	memset(&b, OTHER_GARBAGE, sizeof b);
	run_script(&a);
	run_script(&b);
	OT_EXPECT(sim_hash(&a) == sim_hash(&b));
	return 0;
}

static int test_a_fixed_script_gives_a_fixed_hash(void)
{
	static sim_state state;
	run_script(&state);
	OT_EXPECT(sim_hash(&state) == k_script_hash);
	return 0;
}

typedef struct field_case {
	const char *name;
	size_t offset;
	size_t size;
} field_case;

#define FIELD(member) { #member, offsetof(sim_state, member), sizeof(((sim_state *)NULL)->member) }

static const field_case k_hashed_fields[] = {
	FIELD(tick),
	FIELD(rng.state),
	FIELD(rng.inc),
	FIELD(player_count),
	FIELD(cheats),
	FIELD(next_serial),
	FIELD(rejected_commands),
	FIELD(entities.x[LIVE_SLOT]),
	FIELD(entities.generation[LIVE_SLOT]),
	FIELD(entities.x[DEAD_SLOT]),
	FIELD(entities.y[DEAD_SLOT]),
	FIELD(entities.heading[DEAD_SLOT]),
	FIELD(entities.move_state[DEAD_SLOT]),
	FIELD(entities.path_next[DEAD_SLOT]),
	FIELD(entities.path_len[DEAD_SLOT]),
	FIELD(entities.path_cut_off[DEAD_SLOT]),
	FIELD(entities.goal_x[DEAD_SLOT]),
	FIELD(entities.goal_y[DEAD_SLOT]),
	FIELD(entities.generation[DEAD_SLOT]),
	FIELD(entities.alive[DEAD_SLOT]),
	FIELD(entities.owner[DEAD_SLOT]),
	FIELD(entities.unit_type[DEAD_SLOT]),
	FIELD(entities.serial[DEAD_SLOT]),
	FIELD(entities.free_list[DEAD_SLOT]),
	FIELD(entities.free_count),
	FIELD(entities.path_x[LIVE_SLOT]),
	FIELD(entities.path_x[DEAD_SLOT]),
	FIELD(entities.path_y[DEAD_SLOT]),
	FIELD(map.width),
	FIELD(map.height),
	FIELD(map.terrain[0]),
	FIELD(map.terrain[LAST_MAP_TILE]),
	FIELD(cost[SIM_MOVEMENT_FOOT][0]),
	FIELD(cost[SIM_MOVEMENT_TRACKED][LAST_MAP_TILE]),
	FIELD(min_cost[SIM_MOVEMENT_FOOT]),
	FIELD(min_cost[SIM_MOVEMENT_TRACKED]),
	FIELD(region[SIM_MOVEMENT_FOOT][0]),
	FIELD(region[SIM_MOVEMENT_TRACKED][LAST_MAP_TILE]),
	FIELD(region_count[SIM_MOVEMENT_WHEELED]),
	FIELD(region_tiles[SIM_MOVEMENT_FOOT][1]),
	FIELD(region_tiles[SIM_MOVEMENT_WHEELED][WHEELED_REGIONS]),
	FIELD(unit_type_count),
	FIELD(unit_type[LAST_UNIT_TYPE].tiles_per_tick),
	FIELD(unit_type[LAST_UNIT_TYPE].turn_per_tick),
	FIELD(unit_type[LAST_UNIT_TYPE].movement),
};

static bool hash_sees_byte(const sim_state *base, size_t offset)
{
	static sim_state changed;
	changed = *base;
	uint8_t *bytes = (uint8_t *)&changed;
	bytes[offset] = (uint8_t)(bytes[offset] ^ 1U);
	return (bool)(sim_hash(&changed) != sim_hash(base));
}

static int test_the_hash_sees_every_field_and_dead_slots(void)
{
	static sim_state base;
	run_script(&base);
	OT_EXPECT(base.entities.alive[LIVE_SLOT] && !base.entities.alive[DEAD_SLOT]);
	OT_EXPECT(has_the_maps_costs(&base, test_map()));
	for (size_t i = 0; i < OT_TEST_COUNT(k_hashed_fields); i++) {
		const field_case *field = &k_hashed_fields[i];
		/* Bit 0 of the first and the last byte in memory, so on either byte order both the low and the
		 * high byte change. */
		if (!hash_sees_byte(&base, field->offset) || !hash_sees_byte(&base, field->offset + field->size - 1)) {
			(void)fprintf(stderr, "the hash misses part of %s\n", field->name);
			return 1;
		}
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_spawns_hand_out_ascending_indices_and_serials),
	OT_TEST_CASE(test_a_spawned_unit_is_idle_and_belongs_to_its_player),
	OT_TEST_CASE(test_a_destroyed_slot_is_reused_last_in_first_out_with_a_new_generation),
	OT_TEST_CASE(test_a_generation_wraps_past_zero),
	OT_TEST_CASE(test_a_full_pool_rejects_a_spawn),
	OT_TEST_CASE(test_the_first_of_two_spawns_racing_for_the_last_slot_wins),
	OT_TEST_CASE(test_spawn_needs_cheats),
	OT_TEST_CASE(test_a_spawn_needs_a_tile_its_unit_type_can_cross),
	OT_TEST_CASE(test_stop_skips_stale_handles_and_other_players_units),
	OT_TEST_CASE(test_move_skips_stale_handles_and_other_players_units),
	OT_TEST_CASE(test_a_move_order_holds_until_a_stop),
	OT_TEST_CASE(test_a_move_to_the_units_own_tile_leaves_it_idle),
	OT_TEST_CASE(test_destroy_skips_other_players_units),
	OT_TEST_CASE(test_each_step_advances_the_tick),
	OT_TEST_CASE(test_a_unit_stands_at_the_center_of_its_spawn_tile),
	OT_TEST_CASE(test_the_live_count_follows_spawns_and_destroys),
	OT_TEST_CASE(test_a_snapshot_lists_live_entities_in_index_order),
	OT_TEST_CASE(test_the_state_takes_its_map_cost_maps_and_unit_types_from_the_match),
	OT_TEST_CASE(test_each_class_splits_the_map_into_the_regions_it_can_drive_between),
	OT_TEST_CASE(test_two_runs_from_different_memory_hash_the_same),
	OT_TEST_CASE(test_a_fixed_script_gives_a_fixed_hash),
	OT_TEST_CASE(test_the_hash_sees_every_field_and_dead_slots),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
