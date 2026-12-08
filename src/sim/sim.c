#include "sim/sim.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "core/fx.h"
#include "core/rng.h"

enum {
	FIRST_GENERATION = 1,
};

static_assert(SIM_MAX_ENTITIES <= UINT16_MAX + 1, "an entity index fits in the handle's 16 index bits");

static const uint32_t k_generation_shift = 16U;
static const uint32_t k_index_mask = 0xFFFFU;

static const uint64_t k_rng_stream = 0;
static const core_fx k_tile_center = CORE_FX_ONE / 2;

static uint16_t generation_of(sim_entity entity)
{
	return (uint16_t)(entity.bits >> k_generation_shift);
}

static sim_entity make_entity(uint32_t index, uint16_t generation)
{
	return (sim_entity){ ((uint32_t)generation << k_generation_shift) | index };
}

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

uint32_t sim_entity_index(sim_entity entity)
{
	return entity.bits & k_index_mask;
}

bool sim_entity_alive(const sim_state *state, sim_entity entity)
{
	const uint32_t index = sim_entity_index(entity);
	if (index >= SIM_MAX_ENTITIES) {
		return false;
	}
	return (bool)(state->entities.alive[index] && state->entities.generation[index] == generation_of(entity));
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

sim_entity sim_entity_by_serial(const sim_state *state, uint32_t serial)
{
	const sim_entities *entities = &state->entities;
	for (uint32_t i = 0; i < SIM_MAX_ENTITIES; i++) {
		if (entities->alive[i] && entities->serial[i] == serial) {
			return make_entity(i, entities->generation[i]);
		}
	}
	return SIM_NO_ENTITY;
}

void sim_init(sim_state *state, const sim_match *match)
{
	assert(match->player_count >= 1 && match->player_count <= SIM_MAX_PLAYERS);
	memset(state, 0, sizeof *state);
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

static bool spawn(sim_state *state, const sim_command *command)
{
	sim_entities *entities = &state->entities;
	if (!state->cheats || entities->free_count == 0) {
		return false;
	}
	entities->free_count--;
	const uint16_t index = entities->free_list[entities->free_count];
	entities->x[index] = tile_center(command->target_x);
	entities->y[index] = tile_center(command->target_y);
	entities->heading[index] = 0;
	entities->move_state[index] = SIM_MOVE_IDLE;
	entities->alive[index] = true;
	entities->owner[index] = command->player;
	entities->unit_type[index] = command->unit_type;
	entities->serial[index] = state->next_serial;
	state->next_serial++;
	return true;
}

static bool stop(sim_state *state, const sim_command *command)
{
	for (uint32_t i = 0; i < command->entity_count; i++) {
		const sim_entity entity = command->entities[i];
		if (!sim_entity_alive(state, entity)) {
			continue;
		}
		state->entities.move_state[sim_entity_index(entity)] = SIM_MOVE_IDLE;
	}
	return true;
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
	for (uint32_t i = 0; i < command->entity_count; i++) {
		const sim_entity entity = command->entities[i];
		if (!sim_entity_alive(state, entity)) {
			continue;
		}
		free_slot(&state->entities, sim_entity_index(entity));
	}
	return true;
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
	}
	assert(false);
	return false;
}

void sim_step(sim_state *state, const sim_command_list *commands)
{
	assert(commands->count <= SIM_MAX_COMMANDS);
	for (uint32_t i = 0; i < commands->count; i++) {
		if (!apply(state, &commands->commands[i])) {
			state->rejected_commands++;
		}
	}
	state->tick++;
}
