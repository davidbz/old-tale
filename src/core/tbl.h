#ifndef CORE_TBL_H
#define CORE_TBL_H

#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

typedef struct core_tbl_section {
	core_str kind;
	core_str name;
	int32_t line;
	int32_t first_field;
	int32_t field_count;
} core_tbl_section;

typedef struct core_tbl_field {
	core_str key;
	core_str value;
	int32_t line;
} core_tbl_field;

typedef struct core_tbl {
	core_tbl_section *sections;
	int32_t section_capacity;
	int32_t section_count;
	core_tbl_field *fields;
	int32_t field_capacity;
	int32_t field_count;
} core_tbl;

/* Every view points into text, so text must outlive tbl. The caller sets the
 * arrays and capacities. On failure, tbl holds no sections or fields, and
 * *error_line is the 1-based line at fault. On success, *error_line is untouched. */
OT_MUST_USE ot_err core_tbl_parse(const char *text, int32_t len, core_tbl *tbl, int32_t *error_line);

/* OT_OK when value is a name: one or more of a to z, 0 to 9, and _. */
OT_MUST_USE ot_err core_tbl_check_name(core_str value);

#endif
