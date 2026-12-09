#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "core/ot_err.h"
#include "core/rng.h"
#include "ot_test.h"
#include "sim/sim.h"

enum {
	PLAYERS = 2,
	LAST_PLAYER = PLAYERS - 1,
	UNIT_TYPES = 3,
	LAST_UNIT_TYPE = UNIT_TYPES - 1,
	MAP_WIDTH = 32,
	MAP_HEIGHT = 24,
	LAST_X = MAP_WIDTH - 1,
	LAST_Y = MAP_HEIGHT - 1,
	UNKNOWN_KIND = SIM_CMD_MOVE + 1,
	HANDLE_INDICES = 8,
	HANDLE_GENERATIONS = 3,
};

static const sim_map k_map = { .width = MAP_WIDTH, .height = MAP_HEIGHT };
static const sim_terrain k_terrain = { .count = 1, .cost = { { 1 }, { 1 }, { 1 } } };
static const sim_units k_units = { .count = UNIT_TYPES };
static const sim_match k_match = { .player_count = PLAYERS, .map = &k_map, .terrain = &k_terrain, .units = &k_units };
static const uint64_t k_sweep_seed = 0x5EEDULL;
static const uint64_t k_sweep_stream = 0;
static const uint32_t k_handle_generation_shift = 16U;

typedef struct command_case {
	const char *name;
	sim_command command;
	ot_err expected;
} command_case;

static const command_case k_cases[] = {
	{
		"spawn",
		{ .kind = SIM_CMD_SPAWN, .unit_type = LAST_UNIT_TYPE, .target_x = LAST_X, .target_y = LAST_Y },
		OT_OK,
	},
	{ "stop", { .player = LAST_PLAYER, .kind = SIM_CMD_STOP, .entity_count = SIM_COMMAND_MAX_ENTITIES }, OT_OK },
	{ "destroy", { .kind = SIM_CMD_DESTROY, .entity_count = 1 }, OT_OK },
	{ "unknown kind", { .kind = UNKNOWN_KIND, .entity_count = 1 }, OT_ERR_SIM_COMMAND_KIND },
	{ "player", { .player = PLAYERS, .kind = SIM_CMD_STOP, .entity_count = 1 }, OT_ERR_SIM_COMMAND_PLAYER },
	{ "player past the match", { .player = SIM_MAX_PLAYERS - 1, .kind = SIM_CMD_SPAWN }, OT_ERR_SIM_COMMAND_PLAYER },
	{
		"too many entities",
		{ .kind = SIM_CMD_STOP, .entity_count = SIM_COMMAND_MAX_ENTITIES + 1 },
		OT_ERR_SIM_COMMAND_ENTITY_COUNT,
	},
	{ "spawn with entities", { .kind = SIM_CMD_SPAWN, .entity_count = 1 }, OT_ERR_SIM_SPAWN_ENTITIES },
	{ "unit type", { .kind = SIM_CMD_SPAWN, .unit_type = UNIT_TYPES }, OT_ERR_SIM_SPAWN_UNIT_TYPE },
	{ "spawn past the map's width", { .kind = SIM_CMD_SPAWN, .target_x = MAP_WIDTH }, OT_ERR_SIM_SPAWN_TARGET },
	{ "spawn past the map's height", { .kind = SIM_CMD_SPAWN, .target_y = MAP_HEIGHT }, OT_ERR_SIM_SPAWN_TARGET },
	{ "stop without entities", { .kind = SIM_CMD_STOP }, OT_ERR_SIM_ORDER_NO_ENTITIES },
	{ "destroy without entities", { .kind = SIM_CMD_DESTROY }, OT_ERR_SIM_ORDER_NO_ENTITIES },
	{
		"move",
		{ .kind = SIM_CMD_MOVE, .entity_count = SIM_COMMAND_MAX_ENTITIES, .target_x = LAST_X, .target_y = LAST_Y },
		OT_OK,
	},
	{ "move without entities", { .kind = SIM_CMD_MOVE }, OT_ERR_SIM_ORDER_NO_ENTITIES },
	{
		"move past the map's width",
		{ .kind = SIM_CMD_MOVE, .entity_count = 1, .target_x = MAP_WIDTH },
		OT_ERR_SIM_MOVE_TARGET,
	},
	{
		"move past the map's height",
		{ .kind = SIM_CMD_MOVE, .entity_count = 1, .target_y = MAP_HEIGHT },
		OT_ERR_SIM_MOVE_TARGET,
	},
};

static int test_each_command_gets_its_own_error(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_cases); i++) {
		const command_case *c = &k_cases[i];
		const ot_err got = sim_command_check(&c->command, &k_match);
		if (got != c->expected) {
			(void)fprintf(stderr, "%s: got %s, expected %s\n", c->name, ot_err_str(got), ot_err_str(c->expected));
			return 1;
		}
	}
	return 0;
}

static int test_a_list_fails_on_its_count_or_its_first_bad_command(void)
{
	sim_command_list list = { .count = SIM_MAX_COMMANDS };
	for (uint32_t i = 0; i < SIM_MAX_COMMANDS; i++) {
		list.commands[i] = k_cases[0].command;
	}
	OT_EXPECT_EQ_I64(sim_command_list_check(&list, &k_match), OT_OK);
	list.commands[SIM_MAX_COMMANDS - 1].player = PLAYERS;
	OT_EXPECT_EQ_I64(sim_command_list_check(&list, &k_match), OT_ERR_SIM_COMMAND_PLAYER);
	list.commands[SIM_MAX_COMMANDS - 1] = k_cases[0].command;
	list.count = SIM_MAX_COMMANDS + 1;
	OT_EXPECT_EQ_I64(sim_command_list_check(&list, &k_match), OT_ERR_SIM_COMMAND_LIST_COUNT);
	return 0;
}

static int test_the_first_bad_command_names_the_error(void)
{
	sim_command_list list = { .count = SIM_MAX_COMMANDS };
	for (uint32_t i = 0; i < SIM_MAX_COMMANDS; i++) {
		list.commands[i] = k_cases[0].command;
	}
	list.commands[0].player = PLAYERS;
	list.commands[SIM_MAX_COMMANDS - 1].kind = UNKNOWN_KIND;
	OT_EXPECT_EQ_I64(sim_command_list_check(&list, &k_match), OT_ERR_SIM_COMMAND_PLAYER);
	return 0;
}

static const uint8_t k_player_edges[] = { 0, LAST_PLAYER, PLAYERS, SIM_MAX_PLAYERS - 1, SIM_MAX_PLAYERS, UINT8_MAX };
static const uint8_t k_kind_edges[] = {
	SIM_CMD_SPAWN,
	SIM_CMD_STOP,
	SIM_CMD_DESTROY,
	SIM_CMD_MOVE,
	UNKNOWN_KIND,
	UINT8_MAX,
};
static const uint8_t k_entity_count_edges[] = {
	0,
	1,
	SIM_COMMAND_MAX_ENTITIES,
	SIM_COMMAND_MAX_ENTITIES + 1,
	UINT8_MAX,
};
static const uint8_t k_unit_type_edges[] = { 0, LAST_UNIT_TYPE, UNIT_TYPES, SIM_MAX_UNIT_TYPES, UINT8_MAX };
static const uint8_t k_x_edges[] = { 0, LAST_X, MAP_WIDTH, UINT8_MAX };
static const uint8_t k_y_edges[] = { 0, LAST_Y, MAP_HEIGHT, UINT8_MAX };
static const bool k_cheat_settings[] = { false, true };

static size_t edge_combinations(void)
{
	return OT_TEST_COUNT(k_player_edges) * OT_TEST_COUNT(k_kind_edges) * OT_TEST_COUNT(k_entity_count_edges) *
		OT_TEST_COUNT(k_unit_type_edges) * OT_TEST_COUNT(k_x_edges) * OT_TEST_COUNT(k_y_edges);
}

static uint8_t take_edge(const uint8_t *edges, size_t count, size_t *combination)
{
	const uint8_t edge = edges[*combination % count];
	*combination /= count;
	return edge;
}

static sim_entity small_handle(core_rng *rng)
{
	const uint32_t generation = core_rng_below(rng, HANDLE_GENERATIONS);
	return (sim_entity){ (generation << k_handle_generation_shift) | core_rng_below(rng, HANDLE_INDICES) };
}

static sim_command edge_command(size_t combination, core_rng *rng)
{
	sim_command command = { 0 };
	command.player = take_edge(k_player_edges, OT_TEST_COUNT(k_player_edges), &combination);
	command.kind = take_edge(k_kind_edges, OT_TEST_COUNT(k_kind_edges), &combination);
	command.entity_count = take_edge(k_entity_count_edges, OT_TEST_COUNT(k_entity_count_edges), &combination);
	command.unit_type = take_edge(k_unit_type_edges, OT_TEST_COUNT(k_unit_type_edges), &combination);
	command.target_x = take_edge(k_x_edges, OT_TEST_COUNT(k_x_edges), &combination);
	command.target_y = take_edge(k_y_edges, OT_TEST_COUNT(k_y_edges), &combination);
	for (uint32_t i = 0; i < SIM_COMMAND_MAX_ENTITIES; i++) {
		command.entities[i] = small_handle(rng);
	}
	return command;
}

static uint32_t step_every_checked_edge_command(const sim_match *match)
{
	static sim_state state;
	static sim_command_list list;
	sim_init(&state, match);
	core_rng rng;
	core_rng_seed(&rng, k_sweep_seed, k_sweep_stream);
	uint32_t stepped = 0;
	for (size_t combination = 0; combination < edge_combinations(); combination++) {
		list.count = 1;
		list.commands[0] = edge_command(combination, &rng);
		if (sim_command_list_check(&list, match) != OT_OK) {
			continue;
		}
		sim_step(&state, &list);
		stepped++;
	}
	return stepped;
}

static int test_a_checked_command_never_breaks_the_step(void)
{
	for (uint32_t players = 1; players <= SIM_MAX_PLAYERS; players++) {
		for (size_t i = 0; i < OT_TEST_COUNT(k_cheat_settings); i++) {
			const sim_match match = {
				.seed = k_sweep_seed,
				.player_count = (uint8_t)players,
				.cheats = k_cheat_settings[i],
				.map = &k_map,
				.terrain = &k_terrain,
				.units = &k_units,
			};
			OT_EXPECT(step_every_checked_edge_command(&match) > 0);
		}
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_command_gets_its_own_error),
	OT_TEST_CASE(test_a_list_fails_on_its_count_or_its_first_bad_command),
	OT_TEST_CASE(test_the_first_bad_command_names_the_error),
	OT_TEST_CASE(test_a_checked_command_never_breaks_the_step),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
