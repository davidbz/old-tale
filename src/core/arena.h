#ifndef CORE_ARENA_H
#define CORE_ARENA_H

#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"

enum {
	CORE_ARENA_MAX_ALIGN = 64,
};

/* A bump allocator over a block that the caller owns. */
typedef struct core_arena {
	uint8_t *base;
	size_t size;
	size_t used;
} core_arena;

/* block is aligned to CORE_ARENA_MAX_ALIGN, so the layout doesn't depend on its address. */
void core_arena_init(core_arena *arena, void *block, size_t size);
/* Zeroed memory. align is a power of two, at most CORE_ARENA_MAX_ALIGN. On OT_ERR_NO_MEMORY the arena is unchanged. */
OT_MUST_USE ot_err core_arena_alloc(core_arena *arena, size_t size, size_t align, void **out);
void core_arena_reset(core_arena *arena);

#endif
