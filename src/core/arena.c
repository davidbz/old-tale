#include "core/arena.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"

void core_arena_init(core_arena *arena, void *block, size_t size)
{
	assert(block != NULL);
	assert((uintptr_t)block % CORE_ARENA_MAX_ALIGN == 0);
	arena->base = block;
	arena->size = size;
	arena->used = 0;
}

OT_MUST_USE ot_err core_arena_alloc(core_arena *arena, size_t size, size_t align, void **out)
{
	assert(align > 0 && align <= CORE_ARENA_MAX_ALIGN && (align & (align - 1)) == 0);
	const size_t padding = (align - (arena->used & (align - 1))) & (align - 1);
	const size_t room = arena->size - arena->used;
	if (padding > room || size > room - padding) {
		return OT_ERR_NO_MEMORY;
	}
	uint8_t *start = arena->base + arena->used + padding;
	memset(start, 0, size);
	arena->used += padding + size;
	*out = start;
	return OT_OK;
}

void core_arena_reset(core_arena *arena)
{
	arena->used = 0;
}
