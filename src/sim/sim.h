#ifndef SIM_SIM_H
#define SIM_SIM_H

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#include "core/fx.h"
#include "core/ot_err.h"
#include "core/rng.h"
#include "core/str.h"
#include "core/tbl.h"

enum {
	SIM_MAX_ENTITIES = 4096,
	SIM_ENTITY_GENERATION_SHIFT = 16,
	SIM_MAX_PLAYERS = 4,
	SIM_MAX_COMMANDS = 64,
	SIM_COMMAND_MAX_ENTITIES = 64,
	SIM_FIRST_SERIAL = 1,
	SIM_MAX_MAP_SIDE = 256,
	SIM_MAX_UNIT_TYPES = 32,
	SIM_MAX_TERRAINS = 32,
	SIM_MAX_MAP_TILES = SIM_MAX_MAP_SIDE * SIM_MAX_MAP_SIDE,
	SIM_IMPASSABLE = 0,
	SIM_NO_REGION = 0,
	SIM_MAX_REGIONS = SIM_MAX_MAP_TILES / 2,
	SIM_PATH_MAX = 128,
	SIM_STREAM_VERSION = 1,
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
	uint16_t path_next[SIM_MAX_ENTITIES];
	uint16_t path_len[SIM_MAX_ENTITIES];

	/* The unit plans again from the last waypoint of a path that did not fit in its row. */
	bool path_cut_off[SIM_MAX_ENTITIES];
	uint8_t goal_x[SIM_MAX_ENTITIES];
	uint8_t goal_y[SIM_MAX_ENTITIES];
	uint16_t generation[SIM_MAX_ENTITIES];
	bool alive[SIM_MAX_ENTITIES];
	uint8_t owner[SIM_MAX_ENTITIES];
	uint8_t unit_type[SIM_MAX_ENTITIES];
	uint32_t serial[SIM_MAX_ENTITIES];
	uint16_t free_list[SIM_MAX_ENTITIES];
	uint32_t free_count;

	/* A row per entity: the tiles where its path turns, and its last tile. */
	uint8_t path_x[SIM_MAX_ENTITIES][SIM_PATH_MAX];
	uint8_t path_y[SIM_MAX_ENTITIES][SIM_PATH_MAX];
} sim_entities;

typedef enum sim_command_kind {
	/* SPAWN and DESTROY are sandbox cheats: they apply only when the match has cheats on. */
	SIM_CMD_SPAWN,
	SIM_CMD_STOP,
	SIM_CMD_DESTROY,
	SIM_CMD_MOVE,
	SIM_CMD_COUNT,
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

/* Text is a view into the text the stream was read from, or into text the writer's caller owns. */
typedef struct sim_stream_header {
	core_str game;
	uint64_t tables;
	core_str map;
	uint64_t seed;
	uint8_t player_count;
	bool cheats;
	core_str start;
} sim_stream_header;

/* commands[first] to commands[first + count - 1] apply in the step that starts at tick. */
typedef struct sim_stream_tick {
	uint32_t tick;
	uint32_t first;
	uint32_t count;
} sim_stream_tick;

/* The caller sets the arrays and their capacities. Ticks increase, and each has 1 to SIM_MAX_COMMANDS commands,
 * stored in tick order. */
typedef struct sim_stream {
	sim_stream_header header;
	sim_stream_tick *ticks;
	int32_t tick_capacity;
	int32_t tick_count;
	sim_command *commands;
	int32_t command_capacity;
	int32_t command_count;
} sim_stream;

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

/* An open tile's place in the heap: f, h, and tile from the high bits down, so keys order as plain integers. */
typedef uint64_t sim_path_key;

enum {
	SIM_PATH_KEY_TILE_BITS = 16,
	SIM_PATH_KEY_H_BITS = 20,
	SIM_PATH_KEY_F_BITS = 28,
	SIM_PATH_KEY_H_SHIFT = SIM_PATH_KEY_TILE_BITS,
	SIM_PATH_KEY_F_SHIFT = SIM_PATH_KEY_H_SHIFT + SIM_PATH_KEY_H_BITS,
};

static_assert(SIM_PATH_KEY_F_BITS + SIM_PATH_KEY_H_BITS + SIM_PATH_KEY_TILE_BITS == CHAR_BIT * sizeof(sim_path_key),
	"the key's fields fill it");

static inline sim_path_key sim_path_key_pack(uint32_t f, uint32_t h, uint16_t tile)
{
	const sim_path_key high = (sim_path_key)f << (uint32_t)SIM_PATH_KEY_F_SHIFT;
	const sim_path_key middle = (sim_path_key)h << (uint32_t)SIM_PATH_KEY_H_SHIFT;
	return high | middle | tile;
}

static inline uint32_t sim_path_key_f(sim_path_key key)
{
	return (uint32_t)(key >> (uint32_t)SIM_PATH_KEY_F_SHIFT);
}

static inline uint32_t sim_path_key_h(sim_path_key key)
{
	return (uint32_t)((key >> (uint32_t)SIM_PATH_KEY_H_SHIFT) & ((UINT64_C(1) << (uint32_t)SIM_PATH_KEY_H_BITS) - 1U));
}

static inline uint16_t sim_path_key_tile(sim_path_key key)
{
	return (uint16_t)(key & ((UINT64_C(1) << (uint32_t)SIM_PATH_KEY_TILE_BITS) - 1U));
}

/* A tile's g, parent, and slot belong to the current search only when seen[tile] == search. */
typedef struct sim_path_scratch {
	uint16_t search;
	int32_t open_count;
	uint16_t seen[SIM_MAX_MAP_TILES];
	uint32_t g[SIM_MAX_MAP_TILES];
	uint16_t parent[SIM_MAX_MAP_TILES];
	uint16_t slot[SIM_MAX_MAP_TILES];
	sim_path_key open[SIM_MAX_MAP_TILES];
} sim_path_scratch;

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
	/* Per class, the cost of the cheapest passable tile on the map, or SIM_IMPASSABLE when none is. */
	uint8_t min_cost[SIM_MOVEMENT_COUNT];
	/* Per class, the tiles a unit can drive between share a region, numbered from 1 in the order of their first
	 * tiles, and an impassable tile is in SIM_NO_REGION. A diagonal step needs both tiles beside it passable, so
	 * steps through shared sides alone reach the same tiles. Two tiles that share a side share a region, so at
	 * most every other tile starts one. */
	uint16_t region[SIM_MOVEMENT_COUNT][SIM_MAX_MAP_TILES];
	uint16_t region_count[SIM_MOVEMENT_COUNT];
	uint32_t region_tiles[SIM_MOVEMENT_COUNT][SIM_MAX_REGIONS + 1];
	uint32_t unit_type_count;
	sim_unit_type unit_type[SIM_MAX_UNIT_TYPES];
	/* Left out of the hash: no search reads what an earlier search left here. */
	sim_path_scratch path_scratch;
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

/* Reads the [stream] section alone, so a caller can load the map and tables it names before it reads the commands.
 * Beyond that section, it checks only the table syntax. tbl is scratch whose arrays the caller sets: a section and a
 * field per line always suffice. On failure, out is untouched and *error_line is the 1-based line at fault. On
 * success, *error_line is untouched. */
OT_MUST_USE ot_err sim_stream_header_parse(
	const char *text, int32_t len, core_tbl *tbl, sim_stream_header *out, int32_t *error_line);
/* Reads a command stream recorded on map, terrain, and units. A header whose tables isn't sim_tables_hash(terrain,
 * units) fails at its tables line with OT_ERR_SIM_STREAM_TABLES. Each command is checked with sim_command_check
 * against the same match, and one that fails the check fails at its first line. tbl is scratch, as for
 * sim_stream_header_parse. On failure, out holds no ticks or commands and *error_line is the 1-based line at fault.
 * On success, *error_line is untouched. */
OT_MUST_USE ot_err sim_stream_parse(const char *text, int32_t len, const sim_map *map, const sim_terrain *terrain,
	const sim_units *units, core_tbl *tbl, sim_stream *out, int32_t *error_line);
/* Writes stream as sim_stream_parse reads it, naming unit types from units. Writes at most cap bytes and sets *len
 * to the whole length, so on OT_ERR_NO_MEMORY *len is the size it needs. */
OT_MUST_USE ot_err sim_stream_write(
	const sim_stream *stream, const sim_units *units, char *buf, int32_t cap, int32_t *len);

void sim_init(sim_state *state, const sim_match *match);
/* The commands must pass sim_command_list_check for the match the state was made from. Applies them in list
 * order, plans paths for new orders, then advances the tick. Each handle must be alive and the command player's,
 * or it is skipped. A spawn needs a tile its unit type can cross. A command that does nothing adds 1 to
 * rejected_commands. */
void sim_step(sim_state *state, const sim_command_list *commands);
/* FNV-1a 64 over every field, dead slots included, as little-endian values. */
uint64_t sim_hash(const sim_state *state);
/* FNV-1a 64 over what the sim reads from the tables: each terrain's name and costs, and each unit type's name and
 * per-tick values. Sheets and the economy values the sim doesn't read stay out, and so does the text's layout. */
uint64_t sim_tables_hash(const sim_terrain *terrain, const sim_units *units);
void sim_snapshot_take(const sim_state *state, sim_snapshot *out);

uint32_t sim_tick(const sim_state *state);
uint32_t sim_live_count(const sim_state *state);

sim_entity sim_entity_make(uint32_t index, uint16_t generation);
uint32_t sim_entity_index(sim_entity entity);
uint16_t sim_entity_generation(sim_entity entity);
bool sim_entity_alive(const sim_state *state, sim_entity entity);
/* The entity must be alive. */
uint8_t sim_entity_owner(const sim_state *state, sim_entity entity);
sim_move_state sim_entity_move_state(const sim_state *state, sim_entity entity);
sim_position sim_entity_position(const sim_state *state, sim_entity entity);
sim_tile sim_entity_tile(const sim_state *state, sim_entity entity);
/* SIM_NO_ENTITY when no live entity has the serial. */
sim_entity sim_entity_by_serial(const sim_state *state, uint32_t serial);

typedef struct sim_path_found {
	int32_t len;
	bool reached;
	bool cut_off;
} sim_path_found;

/* The cheapest 8-way path from `from`, which must be passable, as the tiles where it turns and its last tile. Writes
 * the first `capacity` of them to out and their count to len. cut_off is true when more did not fit. reached is
 * false when `to` is impassable or unreachable: the path then ends on the reachable tile nearest it, ties going to
 * the cheaper to reach, then the lower index. Only the scratch changes. */
sim_path_found sim_path_find(
	sim_state *state, sim_movement movement, sim_tile from, sim_tile to, sim_tile *out, int32_t capacity);

#endif
