#ifndef OT_STREAM_H
#define OT_STREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/tbl.h"
#include "sim/sim.h"

/* What test_sim_stream and cmds_fuzz share: the tables their streams are recorded on, scratch for a read, and the
 * checks on what it read. */

enum {
	OT_STREAM_SECTIONS = 1024,
	OT_STREAM_FIELDS = 8192,
	OT_STREAM_TICKS = 1024,
	OT_STREAM_COMMANDS = 4096,
	OT_STREAM_MAP_WIDTH = 8,
	OT_STREAM_MAP_HEIGHT = 6,
	OT_UNTOUCHED_BYTE = 0xa5,
};

#define OT_STR(text) { text, (int32_t)sizeof(text) - 1 }

static const sim_terrain k_ot_stream_terrain = { .count = 1, .name = { OT_STR("grass") } };
static const sim_units k_ot_stream_units = { .count = 2, .name = { OT_STR("light_tank"), OT_STR("rifleman") } };
static const sim_map k_ot_stream_map = { .width = OT_STREAM_MAP_WIDTH, .height = OT_STREAM_MAP_HEIGHT };

typedef struct ot_stream_store {
	core_tbl_section sections[OT_STREAM_SECTIONS];
	core_tbl_field fields[OT_STREAM_FIELDS];
	sim_stream_tick ticks[OT_STREAM_TICKS];
	sim_command commands[OT_STREAM_COMMANDS];
	core_tbl tbl;
	sim_stream_header header;
	sim_stream stream;
} ot_stream_store;

static inline void ot_stream_store_init(ot_stream_store *s)
{
	s->tbl = (core_tbl){
		.sections = s->sections,
		.section_capacity = OT_STREAM_SECTIONS,
		.fields = s->fields,
		.field_capacity = OT_STREAM_FIELDS,
	};
	s->stream = (sim_stream){
		.ticks = s->ticks,
		.tick_capacity = OT_STREAM_TICKS,
		.commands = s->commands,
		.command_capacity = OT_STREAM_COMMANDS,
	};
}

static inline ot_err ot_stream_parse(ot_stream_store *s, const char *text, int32_t len, int32_t *line)
{
	return sim_stream_parse(
		text, len, &k_ot_stream_map, &k_ot_stream_terrain, &k_ot_stream_units, &s->tbl, &s->stream, line);
}

static inline bool ot_is_untouched(const void *object, size_t size)
{
	const uint8_t *bytes = object;
	for (size_t i = 0; i < size; i++) {
		if (bytes[i] != OT_UNTOUCHED_BYTE) {
			return false;
		}
	}
	return true;
}

static inline bool ot_same_command(const sim_command *a, const sim_command *b)
{
	bool same = (bool)(a->player == b->player && a->kind == b->kind && a->unit_type == b->unit_type &&
		a->entity_count == b->entity_count && a->target_x == b->target_x && a->target_y == b->target_y);
	for (uint32_t i = 0; same && i < a->entity_count; i++) {
		same = (bool)(a->entities[i].bits == b->entities[i].bits);
	}
	return same;
}

#endif
