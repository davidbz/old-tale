#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ot_test.h"
#include "sim/sim.h"

enum {
	WEST = 0,
	EAST = 1,
	PLAYERS = 2,
	TILE_X = 10,
	TILE_Y = 12,
	UNIT_TYPE = 2,
	TICKS = 3,
};

static const uint64_t k_seed = 0x0123456789ABCDEFULL;

static void init(sim_state *state, bool cheats)
{
	const sim_match match = { .seed = k_seed, .player_count = PLAYERS, .cheats = cheats };
	sim_init(state, &match);
}

static sim_command spawn(uint8_t player)
{
	return (sim_command){
		.player = player,
		.kind = SIM_CMD_SPAWN,
		.target_x = TILE_X,
		.target_y = TILE_Y,
		.unit_type = UNIT_TYPE,
	};
}

static sim_command order(sim_command_kind kind, uint8_t player, const sim_entity *entities, size_t count)
{
	sim_command command = { .player = player, .kind = (uint8_t)kind, .entity_count = (uint8_t)count };
	memcpy(command.entities, entities, count * sizeof *entities);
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
	sim_state state;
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
	sim_state state;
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
	sim_state state;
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
	sim_state state;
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
	sim_state state;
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
	sim_state state;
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
	sim_state state;
	init(&state, false);
	step_one(&state, spawn(WEST));
	OT_EXPECT(by_serial(&state, 0).bits == SIM_NO_ENTITY.bits);
	OT_EXPECT_EQ_I64(state.rejected_commands, 1);
	return 0;
}

static int test_destroy_skips_stale_handles(void)
{
	sim_state state;
	init(&state, true);
	step_one(&state, spawn(WEST));
	const sim_entity stale = by_serial(&state, 0);
	step_one(&state, order(SIM_CMD_DESTROY, WEST, &stale, 1));
	step_one(&state, spawn(WEST));
	const sim_entity skipped[] = { stale, { UINT32_MAX }, SIM_NO_ENTITY };
	step_one(&state, order(SIM_CMD_DESTROY, WEST, skipped, OT_TEST_COUNT(skipped)));
	OT_EXPECT(sim_entity_alive(&state, by_serial(&state, 1)));
	return 0;
}

static int test_each_step_advances_the_tick(void)
{
	sim_state state;
	init(&state, false);
	for (uint32_t i = 0; i < TICKS; i++) {
		OT_EXPECT_EQ_I64(state.tick, i);
		step_one(&state, spawn(WEST));
	}
	const sim_command_list empty = { 0 };
	sim_step(&state, &empty);
	OT_EXPECT_EQ_I64(state.tick, TICKS + 1);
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
	OT_TEST_CASE(test_destroy_skips_stale_handles),
	OT_TEST_CASE(test_each_step_advances_the_tick),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
