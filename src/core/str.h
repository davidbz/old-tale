#ifndef CORE_STR_H
#define CORE_STR_H

#include <stdbool.h>
#include <stdint.h>

typedef struct core_str {
	const char *ptr;
	int32_t len;
} core_str;

core_str core_str_slice(core_str str, int32_t start, int32_t end);
bool core_str_same(core_str a, core_str b);
bool core_str_eq(core_str str, const char *literal);
/* The index of the first c in str, or -1. */
int32_t core_str_find(core_str str, char c);

#endif
