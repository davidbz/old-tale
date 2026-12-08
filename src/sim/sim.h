#ifndef SIM_SIM_H
#define SIM_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "core/fx.h"
#include "core/ot_err.h"
#include "core/rng.h"
#include "core/str.h"

enum {
	SIM_MAX_ENTITIES = 4096,
	SIM_MAX_PLAYERS = 4,
	SIM_MAX_COMMANDS = 64,
	SIM_COMMAND_MAX_ENTITIES = 64,
	SIM_FIRST_SERIAL = 1,
	SIM_MAX_MAP_SIDE = 256,
	SIM_MAX_UNIT_TYPES = 32,
	SIM_MAX_TERRAINS = 32,
	SIM_MAX_MAP_TILES = SIM_MAX_MAP_SIDE * SIM_MAX_MAP_SIDE,
	SIM_IMPASSABLE = 0,
};

typedef enum sim_movement {
	SIM_MOVEMENT_FOOT,
	SIM_MOVEMENT_WHEELED,
	SIM_MOVEMENT_TRACKED,
	SIM_MOVEMENT_COUNT,
} sim_movement;

/* A terrain's index is its place in the file. */
typedef struct sim_terrain {
	uint32_t count;
	core_str name[SIM_MAX_TERRAINS];
	uint8_t cost[SIM_MOVEMENT_COUNT][SIM_MAX_TERRAINS];
} sim_terrain;

typedef struct sim_unit_type {
	core_fx tiles_per_tick;
	core_angle turn_per_tick;
	uint8_t movement;
} sim_unit_type;

/* A unit type is its place in the file. */
typedef struct sim_units {
	uint32_t count;
	core_str name[SIM_MAX_UNIT_TYPES];
	core_str sheet[SIM_MAX_UNIT_TYPES];
	sim_unit_type type[SIM_MAX_UNIT_TYPES];
} sim_units;

/* Row by row: the tile at (x, y) is terrain[y × width + x], an index into the terrain table. */
typedef struct sim_map {
	uint16_t width;
	uint16_t height;
	uint8_t terrain[SIM_MAX_MAP_TILES];
} sim_map;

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

typedef struct sim_position {
	core_fx x;
	core_fx y;
} sim_position;

typedef struct sim_tile {
	int32_t x;
	int32_t y;
} sim_tile;

/* Live entities only, in index order. */
typedef struct sim_snapshot {
	uint32_t tick;
	uint32_t count;
	sim_entity entity[SIM_MAX_ENTITIES];
	uint32_t serial[SIM_MAX_ENTITIES];
	uint8_t owner[SIM_MAX_ENTITIES];
	uint8_t unit_type[SIM_MAX_ENTITIES];
	core_fx x[SIM_MAX_ENTITIES];
	core_fx y[SIM_MAX_ENTITIES];
	core_angle heading[SIM_MAX_ENTITIES];
	uint8_t move_state[SIM_MAX_ENTITIES];
} sim_snapshot;

/* The map was parsed against terrain. */
typedef struct sim_match {
	uint64_t seed;
	uint8_t player_count;
	bool cheats;
	const sim_map *map;
	const sim_terrain *terrain;
	const sim_units *units;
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
	sim_map map;
	uint8_t cost[SIM_MOVEMENT_COUNT][SIM_MAX_MAP_TILES];
	uint32_t unit_type_count;
	sim_unit_type unit_type[SIM_MAX_UNIT_TYPES];
} sim_state;

/* Each parser reads text the caller loaded, and names are views into it, so text must outlive out. On failure,
 * out is untouched and *error_line is the 1-based line at fault, or 1 when the file lacks a section. On success,
 * *error_line is untouched. */
OT_MUST_USE ot_err sim_terrain_parse(const char *text, int32_t len, sim_terrain *out, int32_t *error_line);
/* Converts speed in m/s and turn rate in degrees per second to per-tick values, rounded to nearest. */
OT_MUST_USE ot_err sim_units_parse(const char *text, int32_t len, sim_units *out, int32_t *error_line);
/* Every tile is below terrain->count, and every tile past width × height is 0. */
OT_MUST_USE ot_err sim_map_parse(
	const char *text, int32_t len, const sim_terrain *terrain, sim_map *out, int32_t *error_line);

/* The checks that need no state, for every caller that builds or reads commands for the match. */
OT_MUST_USE ot_err sim_command_check(const sim_command *command, const sim_match *match);
OT_MUST_USE ot_err sim_command_list_check(const sim_command_list *commands, const sim_match *match);

void sim_init(sim_state *state, const sim_match *match);
/* The commands must pass sim_command_list_check for the match the state was made from. Applies them in list
 * order, then advances the tick. Each handle must be alive and the command player's, or it is skipped. A
 * command that does nothing adds 1 to rejected_commands. */
void sim_step(sim_state *state, const sim_command_list *commands);
/* FNV-1a 64 over every field, dead slots included, as little-endian values. */
uint64_t sim_hash(const sim_state *state);
void sim_snapshot_take(const sim_state *state, sim_snapshot *out);

uint32_t sim_tick(const sim_state *state);
uint32_t sim_live_count(const sim_state *state);

uint32_t sim_entity_index(sim_entity entity);
bool sim_entity_alive(const sim_state *state, sim_entity entity);
/* The entity must be alive. */
uint8_t sim_entity_owner(const sim_state *state, sim_entity entity);
sim_move_state sim_entity_move_state(const sim_state *state, sim_entity entity);
sim_position sim_entity_position(const sim_state *state, sim_entity entity);
sim_tile sim_entity_tile(const sim_state *state, sim_entity entity);
/* SIM_NO_ENTITY when no live entity has the serial. */
sim_entity sim_entity_by_serial(const sim_state *state, uint32_t serial);

#endif
