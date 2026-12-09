#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "sim/sim.h"

static_assert(SIM_MAX_MAP_SIDE - 1 == UINT8_MAX, "a uint8_t target reaches every tile of the largest map");

static bool on_map(const sim_command *command, const sim_match *match)
{
	return (bool)(command->target_x < match->map->width && command->target_y < match->map->height);
}

static ot_err check_spawn(const sim_command *command, const sim_match *match)
{
	if (command->entity_count != 0) {
		return OT_ERR_SIM_SPAWN_ENTITIES;
	}
	if (command->unit_type >= match->units->count) {
		return OT_ERR_SIM_SPAWN_UNIT_TYPE;
	}
	if (!on_map(command, match)) {
		return OT_ERR_SIM_SPAWN_TARGET;
	}
	return OT_OK;
}

static ot_err check_order(const sim_command *command)
{
	if (command->entity_count == 0) {
		return OT_ERR_SIM_ORDER_NO_ENTITIES;
	}
	return OT_OK;
}

static ot_err check_move(const sim_command *command, const sim_match *match)
{
	const ot_err err = check_order(command);
	if (err != OT_OK) {
		return err;
	}
	if (!on_map(command, match)) {
		return OT_ERR_SIM_MOVE_TARGET;
	}
	return OT_OK;
}

static ot_err check_kind(const sim_command *command, const sim_match *match)
{
	switch ((sim_command_kind)command->kind) {
	case SIM_CMD_SPAWN:
		return check_spawn(command, match);
	case SIM_CMD_STOP:
	case SIM_CMD_DESTROY:
		return check_order(command);
	case SIM_CMD_MOVE:
		return check_move(command, match);
	case SIM_CMD_COUNT:
		break;
	}
	return OT_ERR_SIM_COMMAND_KIND;
}

ot_err sim_command_check(const sim_command *command, const sim_match *match)
{
	if (command->player >= match->player_count) {
		return OT_ERR_SIM_COMMAND_PLAYER;
	}
	if (command->entity_count > SIM_COMMAND_MAX_ENTITIES) {
		return OT_ERR_SIM_COMMAND_ENTITY_COUNT;
	}
	return check_kind(command, match);
}

ot_err sim_command_list_check(const sim_command_list *commands, const sim_match *match)
{
	if (commands->count > SIM_MAX_COMMANDS) {
		return OT_ERR_SIM_COMMAND_LIST_COUNT;
	}
	for (uint32_t i = 0; i < commands->count; i++) {
		const ot_err err = sim_command_check(&commands->commands[i], match);
		if (err != OT_OK) {
			return err;
		}
	}
	return OT_OK;
}
