#include "core/str.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

core_str core_str_slice(core_str str, int32_t start, int32_t end)
{
	assert(start >= 0 && start <= end && end <= str.len);
	return (core_str){ .ptr = str.ptr + start, .len = end - start };
}

bool core_str_same(core_str a, core_str b)
{
	return (bool)(a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0));
}

bool core_str_eq(core_str str, const char *literal)
{
	const size_t len = strlen(literal);
	return (bool)((size_t)str.len == len && (len == 0 || memcmp(str.ptr, literal, len) == 0));
}

int32_t core_str_find(core_str str, char c)
{
	for (int32_t i = 0; i < str.len; i++) {
		if (str.ptr[i] == c) {
			return i;
		}
	}
	return -1;
}
