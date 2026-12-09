#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/fx.h"
#include "core/ot_err.h"
#include "ot_test.h"
#include "sim/sim.h"

enum {
	PLAYER = 0,
	TANK = 0,
	DRIVE_ARCS_PER_TURN = 16,
	DRIVE_ARC = CORE_ANGLE_FULL_TURN / DRIVE_ARCS_PER_TURN,
	TICK_LIMIT = 2000,
	GROUP = 9,
	CROWDED = 3,
	STOPPED_TICKS = 40,
	MOVING_TICKS = 10,
	OPEN = 0,
	WALL = 1,
	SERPENTINE_WALLS = 80,
	SERPENTINE_HEIGHT = (2 * SERPENTINE_WALLS) + 1,
	LONG_PATH = 4 * SIM_PATH_MAX,
	HASHED_TICKS = 200,
	STOP_TICK = 60,
	STOPPED = 3,
	GARBAGE = 0xA5,
	OTHER_GARBAGE = 0x5A,
	RIVER_HEIGHT = 10,
	BANK_UNITS = 5,
};

#define WEST_FIELD { 5, 9 }
#define EAST_FIELD { 12, 9 }

static const sim_tile k_west_field = WEST_FIELD;
static const sim_tile k_east_field = EAST_FIELD;
static const sim_tile k_pond_west = { 18, 17 };
static const sim_tile k_pond_east = { 29, 17 };
static const sim_tile k_pond_middle = { 24, 17 };
static const sim_tile k_north_of_pond = { 28, 10 };
static const sim_tile k_pond_north_bank[] = { { 24, 14 }, { 25, 14 } };
static const sim_tile k_group_start = { 24, 9 };
static const sim_tile k_group_target = { 24, 5 };
static const sim_tile k_far_corner = { 28, 3 };
static const sim_tile k_west_of_river = { 2, 5 };
static const sim_tile k_in_river = { 10, 5 };
static const sim_tile k_near_bank[] = { { 9, 5 }, { 9, 6 } };
static const sim_tile k_east_bank = { 3, 0 };
static const sim_tile k_west_end = { 0, 0 };
static const sim_tile k_west_bank = { 1, 0 };

/* The east unit, then four west units on a west bank of two tiles: two take its tiles, two head for the target. */
static const sim_tile k_bank_ends[BANK_UNITS] = { { 3, 0 }, { 1, 0 }, { 0, 0 }, { 1, 0 }, { 1, 0 } };

/* The target, then ring 1: its four sides clockwise from north, then its four corners. */
static const sim_tile k_group_offsets[GROUP] = {
	{ 0, 0 },
	{ 0, -1 },
	{ 1, 0 },
	{ 0, 1 },
	{ -1, 0 },
	{ 1, -1 },
	{ 1, 1 },
	{ -1, 1 },
	{ -1, -1 },
};

static const sim_terrain k_walls = {
	.count = 2,
	.cost = { { 1, SIM_IMPASSABLE }, { 1, SIM_IMPASSABLE }, { 1, SIM_IMPASSABLE } },
};
static const sim_units k_fast = { .count = 1, .type = { { CORE_FX_ONE, CORE_ANGLE_HALF_TURN, SIM_MOVEMENT_FOOT } } };

static sim_terrain g_terrain;
static sim_units g_units;
static sim_map g_map;

static bool parse_crossroads(void)
{
	size_t terrain_size = 0;
	size_t units_size = 0;
	size_t map_size = 0;
	int32_t line = 0;
	char *terrain = SDL_LoadFile(OT_DATA_DIR "/terrain.tbl", &terrain_size);
	char *units = SDL_LoadFile(OT_DATA_DIR "/units.tbl", &units_size);
	char *map = SDL_LoadFile(OT_DATA_DIR "/maps/crossroads_small.map", &map_size);
	const bool parsed = (bool)(terrain != NULL && units != NULL && map != NULL &&
		sim_terrain_parse(terrain, (int32_t)terrain_size, &g_terrain, &line) == OT_OK &&
		sim_units_parse(units, (int32_t)units_size, &g_units, &line) == OT_OK &&
		sim_map_parse(map, (int32_t)map_size, &g_terrain, &g_map, &line) == OT_OK);
	SDL_free(map);
	SDL_free(units);
	SDL_free(terrain);
	return parsed;
}

static void init(sim_state *state, const sim_map *map, const sim_terrain *terrain, const sim_units *units)
{
	const sim_match match = {
		.player_count = 1,
		.cheats = true,
		.map = map,
		.terrain = terrain,
		.units = units,
	};
	sim_init(state, &match);
}

static bool init_crossroads(sim_state *state)
{
	if (!parse_crossroads()) {
		return false;
	}
	init(state, &g_map, &g_terrain, &g_units);
	return true;
}

static void step(sim_state *state, const sim_command *commands, uint32_t count)
{
	static sim_command_list list;
	list.count = count;
	memcpy(list.commands, commands, count * sizeof *commands);
	sim_step(state, &list);
}

static void idle_step(sim_state *state)
{
	static const sim_command_list k_none = { .count = 0 };
	sim_step(state, &k_none);
}

/* No test here destroys a unit, so serials follow the live count. */
static sim_entity spawn(sim_state *state, sim_tile tile)
{
	const uint32_t serial = SIM_FIRST_SERIAL + sim_live_count(state);
	const sim_command command = {
		.player = PLAYER,
		.kind = SIM_CMD_SPAWN,
		.unit_type = TANK,
		.target_x = (uint8_t)tile.x,
		.target_y = (uint8_t)tile.y,
	};
	step(state, &command, 1);
	return sim_entity_by_serial(state, serial);
}

static sim_command order(sim_command_kind kind, const sim_entity *units, uint32_t count, sim_tile target)
{
	sim_command command = { .player = PLAYER, .kind = (uint8_t)kind, .entity_count = (uint8_t)count };
	memcpy(command.entities, units, count * sizeof *units);
	command.target_x = (uint8_t)target.x;
	command.target_y = (uint8_t)target.y;
	return command;
}

static void move(sim_state *state, const sim_entity *units, uint32_t count, sim_tile target)
{
	const sim_command command = order(SIM_CMD_MOVE, units, count, target);
	step(state, &command, 1);
}

static bool all_idle(const sim_state *state, const sim_entity *units, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		if (sim_entity_move_state(state, units[i]) != SIM_MOVE_IDLE) {
			return false;
		}
	}
	return true;
}

static bool run_until_idle(sim_state *state, const sim_entity *units, uint32_t count)
{
	for (uint32_t tick = 0; tick < TICK_LIMIT; tick++) {
		if (all_idle(state, units, count)) {
			return true;
		}
		idle_step(state);
	}
	return false;
}

static bool at_center_of(const sim_state *state, sim_entity unit, sim_tile tile)
{
	const sim_position position = sim_entity_position(state, unit);
	const core_fx half = CORE_FX_ONE / 2;
	return (bool)(position.x == (tile.x * CORE_FX_ONE) + half && position.y == (tile.y * CORE_FX_ONE) + half);
}

static int32_t heading_of(const sim_state *state, sim_entity unit)
{
	static sim_snapshot snapshot;
	sim_snapshot_take(state, &snapshot);
	for (uint32_t i = 0; i < snapshot.count; i++) {
		if (snapshot.entity[i].bits == unit.bits) {
			return snapshot.heading[i];
		}
	}
	return -1;
}

static bool same_position(sim_position a, sim_position b)
{
	return (bool)(a.x == b.x && a.y == b.y);
}

typedef struct drive_case {
	sim_tile from;
	sim_tile to;
	int32_t turn_sign;
	int32_t facing;
} drive_case;

static const drive_case k_right_turn = { WEST_FIELD, EAST_FIELD, 1, CORE_ANGLE_QUARTER_TURN };
static const drive_case k_left_turn = { EAST_FIELD, WEST_FIELD, -1, CORE_ANGLE_FULL_TURN - CORE_ANGLE_QUARTER_TURN };

static int32_t magnitude(int32_t value)
{
	return value < 0 ? -value : value;
}

/* A tank turns in place until it is a drive arc short of a quarter turn. */
static int turns_in_place(sim_state *state, sim_entity tank, const drive_case *c)
{
	const sim_position start = sim_entity_position(state, tank);
	const int32_t turn = g_units.type[TANK].turn_per_tick;
	move(state, &tank, 1, c->to);
	int32_t steps = 1;
	for (; sim_entity_move_state(state, tank) == SIM_MOVE_TURNING; steps++) {
		OT_EXPECT_EQ_I64(heading_of(state, tank), (core_angle)(c->turn_sign * steps * turn));
		OT_EXPECT(same_position(sim_entity_position(state, tank), start));
		idle_step(state);
	}
	OT_EXPECT_EQ_I64(steps, (CORE_ANGLE_QUARTER_TURN - DRIVE_ARC + turn - 1) / turn);
	return 0;
}

static bool one_step_along_the_row(sim_position start, sim_position from, sim_position to)
{
	return (bool)(to.y == start.y && magnitude(to.x - from.x) <= g_units.type[TANK].tiles_per_tick);
}

static int drives_no_faster_than_its_speed(sim_state *state, sim_entity tank, sim_position start, sim_tile to)
{
	sim_position last = sim_entity_position(state, tank);
	OT_EXPECT(one_step_along_the_row(start, start, last));
	for (uint32_t tick = 0; sim_entity_move_state(state, tank) == SIM_MOVE_MOVING; tick++) {
		OT_EXPECT(tick < TICK_LIMIT && !at_center_of(state, tank, to));
		idle_step(state);
		const sim_position now = sim_entity_position(state, tank);
		OT_EXPECT(one_step_along_the_row(start, last, now));
		last = now;
	}
	return 0;
}

static bool idle_on(const sim_state *state, sim_entity tank, sim_tile tile, int32_t facing)
{
	return (bool)(sim_entity_move_state(state, tank) == SIM_MOVE_IDLE && at_center_of(state, tank, tile) &&
		heading_of(state, tank) == facing);
}

static int turns_in_place_then_drives_and_stops_on_its_target(const drive_case *c)
{
	static sim_state state;
	OT_EXPECT(init_crossroads(&state));
	const sim_entity tank = spawn(&state, c->from);
	const sim_position start = sim_entity_position(&state, tank);
	OT_EXPECT(turns_in_place(&state, tank, c) == 0);
	OT_EXPECT(drives_no_faster_than_its_speed(&state, tank, start, c->to) == 0);
	OT_EXPECT(idle_on(&state, tank, c->to, c->facing));
	return 0;
}

static int test_a_tank_turns_right_in_place_then_drives_and_stops_on_its_target(void)
{
	return turns_in_place_then_drives_and_stops_on_its_target(&k_right_turn);
}

static int test_a_tank_turns_left_in_place_then_drives_and_stops_on_its_target(void)
{
	return turns_in_place_then_drives_and_stops_on_its_target(&k_left_turn);
}

static bool on_tracked_ground(const sim_state *state, sim_entity unit)
{
	const sim_tile tile = sim_entity_tile(state, unit);
	const uint8_t kind = g_map.terrain[(tile.y * g_map.width) + tile.x];
	return g_terrain.cost[SIM_MOVEMENT_TRACKED][kind] != SIM_IMPASSABLE;
}

static int test_a_tank_drives_around_the_pond_on_dry_ground(void)
{
	static sim_state state;
	OT_EXPECT(init_crossroads(&state));
	const sim_entity tank = spawn(&state, k_pond_west);
	move(&state, &tank, 1, k_pond_east);
	for (uint32_t tick = 0; sim_entity_move_state(&state, tank) != SIM_MOVE_IDLE; tick++) {
		OT_EXPECT(tick < TICK_LIMIT && on_tracked_ground(&state, tank));
		idle_step(&state);
	}
	OT_EXPECT(at_center_of(&state, tank, k_pond_east));
	return 0;
}

static int test_a_group_takes_the_tiles_around_its_target_in_handle_order(void)
{
	static sim_state state;
	OT_EXPECT(init_crossroads(&state));
	sim_entity group[GROUP];
	for (uint32_t i = 0; i < GROUP; i++) {
		group[GROUP - 1 - i] = spawn(&state, k_group_start);
	}
	move(&state, group, GROUP, k_group_target);
	OT_EXPECT(run_until_idle(&state, group, GROUP));
	for (uint32_t i = 0; i < GROUP; i++) {
		const sim_tile expected = { k_group_target.x + k_group_offsets[i].x, k_group_target.y + k_group_offsets[i].y };
		OT_EXPECT(at_center_of(&state, group[i], expected));
	}
	return 0;
}

static int test_tanks_sent_into_the_pond_end_on_the_bank_tiles_nearest_the_target(void)
{
	static sim_state state;
	OT_EXPECT(init_crossroads(&state));
	sim_entity pair[OT_TEST_COUNT(k_pond_north_bank)];
	for (size_t i = 0; i < OT_TEST_COUNT(pair); i++) {
		pair[i] = spawn(&state, k_north_of_pond);
	}
	move(&state, pair, OT_TEST_COUNT(pair), k_pond_middle);
	OT_EXPECT(run_until_idle(&state, pair, OT_TEST_COUNT(pair)));
	for (size_t i = 0; i < OT_TEST_COUNT(pair); i++) {
		OT_EXPECT(at_center_of(&state, pair[i], k_pond_north_bank[i]));
	}
	return 0;
}

static bool run_while(sim_state *state, sim_entity unit, sim_move_state move_state, uint32_t ticks)
{
	for (uint32_t tick = 0; tick < ticks && sim_entity_move_state(state, unit) == move_state; tick++) {
		idle_step(state);
	}
	return sim_entity_move_state(state, unit) != move_state;
}

static bool holds_still(sim_state *state, sim_entity unit, uint32_t ticks)
{
	const sim_position held = sim_entity_position(state, unit);
	bool still = true;
	for (uint32_t tick = 0; tick < ticks; tick++) {
		idle_step(state);
		still = (bool)(still && same_position(sim_entity_position(state, unit), held) &&
			sim_entity_move_state(state, unit) == SIM_MOVE_IDLE);
	}
	return still;
}

static int test_stop_halts_a_moving_tank_where_it_is(void)
{
	static sim_state state;
	OT_EXPECT(init_crossroads(&state));
	const sim_entity tank = spawn(&state, k_west_field);
	const sim_position start = sim_entity_position(&state, tank);
	move(&state, &tank, 1, k_east_field);
	OT_EXPECT(run_while(&state, tank, SIM_MOVE_TURNING, TICK_LIMIT) &&
		!run_while(&state, tank, SIM_MOVE_MOVING, MOVING_TICKS));
	const sim_command stop = order(SIM_CMD_STOP, &tank, 1, k_west_field);
	step(&state, &stop, 1);
	const sim_position stopped = sim_entity_position(&state, tank);
	OT_EXPECT(stopped.x > start.x && stopped.y == start.y);
	OT_EXPECT(holds_still(&state, tank, STOPPED_TICKS));
	return 0;
}

/* Row y of the map is pattern[y % pattern_rows]. */
static void init_walls(sim_state *state, int32_t height, const char *const *pattern, int32_t pattern_rows)
{
	static sim_map map;
	map.width = (uint16_t)strlen(pattern[0]);
	map.height = (uint16_t)height;
	for (int32_t y = 0; y < height; y++) {
		for (int32_t x = 0; x < map.width; x++) {
			map.terrain[(y * map.width) + x] = pattern[y % pattern_rows][x] == '#' ? WALL : OPEN;
		}
	}
	init(state, &map, &k_walls, &k_fast);
}

static const char *const k_serpentine[] = { "...", "##.", "...", ".##" };
static const char *const k_crowded[] = { "..#" };
static const char *const k_river[] = { "..........#........." };
static const char *const k_two_banks[] = { "..#.." };

static int test_a_path_longer_than_its_row_still_arrives(void)
{
	static sim_state state;
	static sim_tile waypoints[LONG_PATH];
	init_walls(&state, SERPENTINE_HEIGHT, k_serpentine, OT_TEST_COUNT(k_serpentine));
	const sim_tile start = { 0, 0 };
	const sim_tile goal = { 0, SERPENTINE_HEIGHT - 1 };
	const sim_path_found whole = sim_path_find(&state, SIM_MOVEMENT_FOOT, start, goal, waypoints, LONG_PATH);
	OT_EXPECT(whole.reached && !whole.cut_off && whole.len > SIM_PATH_MAX);
	const sim_entity unit = spawn(&state, start);
	move(&state, &unit, 1, goal);
	OT_EXPECT(run_until_idle(&state, &unit, 1));
	OT_EXPECT(at_center_of(&state, unit, goal));
	return 0;
}

static int test_a_unit_with_no_free_tile_left_heads_for_the_target(void)
{
	static sim_state state;
	init_walls(&state, 1, k_crowded, OT_TEST_COUNT(k_crowded));
	const sim_tile start = { 0, 0 };
	const sim_tile wall = { 2, 0 };
	const sim_tile beside_wall = { 1, 0 };
	sim_entity crowd[CROWDED];
	for (uint32_t i = 0; i < CROWDED; i++) {
		crowd[i] = spawn(&state, start);
	}
	move(&state, crowd, CROWDED, wall);
	OT_EXPECT(run_until_idle(&state, crowd, CROWDED));
	OT_EXPECT(at_center_of(&state, crowd[0], beside_wall) && at_center_of(&state, crowd[1], start));
	OT_EXPECT(at_center_of(&state, crowd[2], beside_wall));
	return 0;
}

static int test_units_sent_into_a_river_stop_on_separate_tiles_of_their_own_bank(void)
{
	static sim_state state;
	init_walls(&state, RIVER_HEIGHT, k_river, OT_TEST_COUNT(k_river));
	sim_entity pair[OT_TEST_COUNT(k_near_bank)];
	for (size_t i = 0; i < OT_TEST_COUNT(pair); i++) {
		pair[i] = spawn(&state, k_west_of_river);
	}
	move(&state, pair, OT_TEST_COUNT(pair), k_in_river);
	OT_EXPECT(run_until_idle(&state, pair, OT_TEST_COUNT(pair)));
	for (size_t i = 0; i < OT_TEST_COUNT(pair); i++) {
		OT_EXPECT(at_center_of(&state, pair[i], k_near_bank[i]));
	}
	return 0;
}

static int test_a_region_fills_with_its_own_claims_only_then_its_units_head_for_the_target(void)
{
	static sim_state state;
	init_walls(&state, 1, k_two_banks, OT_TEST_COUNT(k_two_banks));
	sim_entity units[BANK_UNITS];
	units[0] = spawn(&state, k_east_bank);
	for (uint32_t i = 1; i < BANK_UNITS; i++) {
		units[i] = spawn(&state, k_west_end);
	}
	move(&state, units, BANK_UNITS, k_west_bank);
	OT_EXPECT(run_until_idle(&state, units, BANK_UNITS));
	for (uint32_t i = 0; i < BANK_UNITS; i++) {
		OT_EXPECT(at_center_of(&state, units[i], k_bank_ends[i]));
	}
	return 0;
}

static bool play_script(sim_state *state, uint64_t *hashes)
{
	if (!init_crossroads(state)) {
		return false;
	}
	sim_entity group[GROUP];
	for (uint32_t i = 0; i < GROUP; i++) {
		group[i] = spawn(state, k_west_field);
	}
	move(state, group, GROUP, k_far_corner);
	for (uint32_t tick = 0; tick < HASHED_TICKS; tick++) {
		if (tick == STOP_TICK) {
			const sim_command stop = order(SIM_CMD_STOP, group, STOPPED, k_far_corner);
			step(state, &stop, 1);
		}
		if (tick != STOP_TICK) {
			idle_step(state);
		}
		hashes[tick] = sim_hash(state);
	}
	return true;
}

static int test_the_same_orders_give_the_same_hash_every_tick(void)
{
	static sim_state a;
	static sim_state b;
	static uint64_t a_hashes[HASHED_TICKS];
	static uint64_t b_hashes[HASHED_TICKS];
	memset(&a, GARBAGE, sizeof a);
	memset(&b, OTHER_GARBAGE, sizeof b);
	OT_EXPECT(play_script(&a, a_hashes) && play_script(&b, b_hashes));
	OT_EXPECT(memcmp(a_hashes, b_hashes, sizeof a_hashes) == 0);
	OT_EXPECT(a_hashes[0] != a_hashes[HASHED_TICKS - 1]);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_a_tank_turns_right_in_place_then_drives_and_stops_on_its_target),
	OT_TEST_CASE(test_a_tank_turns_left_in_place_then_drives_and_stops_on_its_target),
	OT_TEST_CASE(test_a_tank_drives_around_the_pond_on_dry_ground),
	OT_TEST_CASE(test_stop_halts_a_moving_tank_where_it_is),
	OT_TEST_CASE(test_a_group_takes_the_tiles_around_its_target_in_handle_order),
	OT_TEST_CASE(test_tanks_sent_into_the_pond_end_on_the_bank_tiles_nearest_the_target),
	OT_TEST_CASE(test_a_path_longer_than_its_row_still_arrives),
	OT_TEST_CASE(test_a_unit_with_no_free_tile_left_heads_for_the_target),
	OT_TEST_CASE(test_units_sent_into_a_river_stop_on_separate_tiles_of_their_own_bank),
	OT_TEST_CASE(test_a_region_fills_with_its_own_claims_only_then_its_units_head_for_the_target),
	OT_TEST_CASE(test_the_same_orders_give_the_same_hash_every_tick),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
