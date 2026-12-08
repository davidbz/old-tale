#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/arena.h"
#include "core/ot_err.h"
#include "ot_test.h"

enum {
	BLOCK_SIZE = 256,
	FILL_BYTE = 0xAB,
	SMALL = 24,
	ODD_BLOCK_SIZE = 127,
};

typedef struct alloc_step {
	size_t size;
	size_t align;
	ot_err want;
	int64_t offset;
} alloc_step;

static const alloc_step k_odd_block_steps[] = {
	{ 1, 1, OT_OK, 0 },
	{ CORE_ARENA_MAX_ALIGN, CORE_ARENA_MAX_ALIGN, OT_ERR_NO_MEMORY, 0 },
	{ sizeof(uint64_t), sizeof(uint64_t), OT_OK, sizeof(uint64_t) },
	{ SMALL, CORE_ARENA_MAX_ALIGN / 2, OT_OK, CORE_ARENA_MAX_ALIGN / 2 },
	{ ODD_BLOCK_SIZE - CORE_ARENA_MAX_ALIGN, CORE_ARENA_MAX_ALIGN, OT_OK, CORE_ARENA_MAX_ALIGN },
	{ 1, 1, OT_ERR_NO_MEMORY, 0 },
};

static int expect_aligned_after_one_byte(core_arena *arena, size_t align)
{
	void *before = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(arena, 1, 1, &before), OT_OK);
	void *p = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(arena, SMALL, align, &p), OT_OK);
	OT_EXPECT((uintptr_t)p % align == 0);
	OT_EXPECT((uint8_t *)p > (uint8_t *)before);
	return 0;
}

static int test_alloc_aligns_after_an_odd_offset(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t block[BLOCK_SIZE];
	core_arena arena;
	core_arena_init(&arena, block, sizeof block);
	OT_EXPECT(expect_aligned_after_one_byte(&arena, 1) == 0);
	OT_EXPECT(expect_aligned_after_one_byte(&arena, sizeof(uint64_t)) == 0);
	OT_EXPECT(expect_aligned_after_one_byte(&arena, CORE_ARENA_MAX_ALIGN) == 0);
	return 0;
}

static int expect_odd_block_layout(uint8_t *block)
{
	core_arena arena;
	core_arena_init(&arena, block, ODD_BLOCK_SIZE);
	for (size_t i = 0; i < OT_TEST_COUNT(k_odd_block_steps); i++) {
		const alloc_step step = k_odd_block_steps[i];
		void *p = NULL;
		OT_EXPECT_EQ_I64(core_arena_alloc(&arena, step.size, step.align, &p), step.want);
		if (step.want != OT_OK) {
			continue;
		}
		OT_EXPECT_EQ_I64((uint8_t *)p - block, step.offset);
	}
	return 0;
}

static int test_layout_does_not_depend_on_the_block_address(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t first[ODD_BLOCK_SIZE];
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t second[ODD_BLOCK_SIZE];
	OT_EXPECT(expect_odd_block_layout(first) == 0);
	OT_EXPECT(expect_odd_block_layout(second) == 0);
	return 0;
}

static int test_alloc_one_byte_too_large_fails_unchanged(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t block[BLOCK_SIZE];
	core_arena arena;
	core_arena_init(&arena, block, sizeof block);
	void *p = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, BLOCK_SIZE + 1, 1, &p), OT_ERR_NO_MEMORY);
	OT_EXPECT_EQ_I64((int64_t)arena.used, 0);
	OT_EXPECT(p == NULL);
	return 0;
}

static int test_alloc_fills_exactly_then_fails_unchanged(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t block[BLOCK_SIZE];
	core_arena arena;
	core_arena_init(&arena, block, sizeof block);
	void *p = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, BLOCK_SIZE, 1, &p), OT_OK);
	OT_EXPECT(p == block);
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, 1, 1, &p), OT_ERR_NO_MEMORY);
	OT_EXPECT_EQ_I64((int64_t)arena.used, BLOCK_SIZE);
	return 0;
}

static int test_alloc_rejects_sizes_that_overflow(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t block[BLOCK_SIZE];
	core_arena arena;
	core_arena_init(&arena, block, sizeof block);
	void *p = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, 1, 1, &p), OT_OK);
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, SIZE_MAX, 1, &p), OT_ERR_NO_MEMORY);
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, SIZE_MAX - 2, sizeof(uint64_t), &p), OT_ERR_NO_MEMORY);
	OT_EXPECT_EQ_I64((int64_t)arena.used, 1);
	return 0;
}

static int test_alloc_zeroes_the_memory(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t block[BLOCK_SIZE];
	memset(block, FILL_BYTE, sizeof block);
	core_arena arena;
	core_arena_init(&arena, block, sizeof block);
	void *p = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, BLOCK_SIZE, 1, &p), OT_OK);
	for (size_t i = 0; i < BLOCK_SIZE; i++) {
		OT_EXPECT_EQ_I64(((uint8_t *)p)[i], 0);
	}
	return 0;
}

static int test_reset_reuses_the_block(void)
{
	alignas(CORE_ARENA_MAX_ALIGN) static uint8_t block[BLOCK_SIZE];
	core_arena arena;
	core_arena_init(&arena, block, sizeof block);
	void *first = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, BLOCK_SIZE, 1, &first), OT_OK);
	memset(first, FILL_BYTE, BLOCK_SIZE);
	core_arena_reset(&arena);
	void *again = NULL;
	OT_EXPECT_EQ_I64(core_arena_alloc(&arena, BLOCK_SIZE, 1, &again), OT_OK);
	OT_EXPECT(again == first);
	for (size_t i = 0; i < BLOCK_SIZE; i++) {
		OT_EXPECT_EQ_I64(((uint8_t *)again)[i], 0);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_alloc_aligns_after_an_odd_offset),
	OT_TEST_CASE(test_layout_does_not_depend_on_the_block_address),
	OT_TEST_CASE(test_alloc_one_byte_too_large_fails_unchanged),
	OT_TEST_CASE(test_alloc_fills_exactly_then_fails_unchanged),
	OT_TEST_CASE(test_alloc_rejects_sizes_that_overflow),
	OT_TEST_CASE(test_alloc_zeroes_the_memory),
	OT_TEST_CASE(test_reset_reuses_the_block),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
