#ifndef OT_STREAM_H
#define OT_STREAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/tbl.h"
#include "sim/sim.h"

/* What test_sim_stream and cmds_fuzz share: scratch for a read, and the checks on what it read. */

enum {
	OT_STREAM_SECTIONS = 1024,
	OT_STREAM_FIELDS = 8192,
	OT_UNTOUCHED_BYTE = 0xa5,
};

typedef struct ot_stream_store {
	core_tbl_section sections[OT_STREAM_SECTIONS];
	core_tbl_field fields[OT_STREAM_FIELDS];
	core_tbl tbl;
	sim_stream_header header;
} ot_stream_store;

static inline void ot_stream_store_init(ot_stream_store *s)
{
	s->tbl = (core_tbl){
		.sections = s->sections,
		.section_capacity = OT_STREAM_SECTIONS,
		.fields = s->fields,
		.field_capacity = OT_STREAM_FIELDS,
	};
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

#endif
