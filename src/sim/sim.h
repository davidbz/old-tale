#ifndef SIM_SIM_H
#define SIM_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "core/fx.h"
#include "core/rng.h"

enum {
	SIM_MAX_ENTITIES = 4096,
	SIM_MAX_PLAYERS = 4,
	SIM_MAX_COMMANDS = 64,
	SIM_COMMAND_MAX_ENTITIES = 64,
	SIM_FIRST_SERIAL = 1,
};

/* Index in the low 16 bits, generation in the high 16. Generations start at 1, so bits == 0 is never live. */
typedef struct sim_entity {
	uint32_t bits;
} sim_entity;

#define SIM_NO_ENTITY ((sim_entity){ 0 })

typedef enum sim_move_state {
	SIM_MOVE_IDLE,
	SIM_MOVE_TURNING,
	SIM_MOVE_MOVING,
} sim_move_state;

typedef struct sim_entities {
	core_fx x[SIM_MAX_ENTITIES];
	core_fx y[SIM_MAX_ENTITIES];
	core_angle heading[SIM_MAX_ENTITIES];
	uint8_t move_state[SIM_MAX_ENTITIES];

	uint16_t generation[SIM_MAX_ENTITIES];
	bool alive[SIM_MAX_ENTITIES];
	uint8_t owner[SIM_MAX_ENTITIES];
	uint8_t unit_type[SIM_MAX_ENTITIES];
	uint32_t serial[SIM_MAX_ENTITIES];
	uint16_t free_list[SIM_MAX_ENTITIES];
	uint32_t free_count;
} sim_entities;

typedef enum sim_command_kind {
	/* SPAWN and DESTROY are sandbox cheats: they apply only when the match has cheats on. */
	SIM_CMD_SPAWN,
	SIM_CMD_STOP,
	SIM_CMD_DESTROY,
} sim_command_kind;

typedef struct sim_command {
	uint8_t player;
	uint8_t kind;
	uint8_t entity_count;
	uint8_t unit_type;
	sim_entity entities[SIM_COMMAND_MAX_ENTITIES];
	uint8_t target_x;
	uint8_t target_y;
} sim_command;

typedef struct sim_command_list {
	uint32_t count;
	sim_command commands[SIM_MAX_COMMANDS];
} sim_command_list;

typedef struct sim_match {
	uint64_t seed;
	uint8_t player_count;
	bool cheats;
} sim_match;

/* No pointers, so a copy is a full snapshot. */
typedef struct sim_state {
	uint32_t tick;
	core_rng rng;
	sim_entities entities;
	uint8_t player_count;
	bool cheats;
	uint32_t next_serial;
	uint32_t rejected_commands;
} sim_state;

void sim_init(sim_state *state, const sim_match *match);
/* Applies the commands in list order, then advances the tick. Each handle must be alive and the command
 * player's, or it is skipped. A command that does nothing adds 1 to rejected_commands. */
void sim_step(sim_state *state, const sim_command_list *commands);
/* FNV-1a 64 over every field, dead slots included, as little-endian values. */
uint64_t sim_hash(const sim_state *state);

uint32_t sim_entity_index(sim_entity entity);
bool sim_entity_alive(const sim_state *state, sim_entity entity);
/* The entity must be alive. */
uint8_t sim_entity_owner(const sim_state *state, sim_entity entity);
sim_move_state sim_entity_move_state(const sim_state *state, sim_entity entity);
/* SIM_NO_ENTITY when no live entity has the serial. */
sim_entity sim_entity_by_serial(const sim_state *state, uint32_t serial);

#endif
