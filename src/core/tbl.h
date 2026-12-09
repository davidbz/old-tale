#ifndef CORE_TBL_H
#define CORE_TBL_H

#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

enum {
	CORE_TBL_DECIMAL_DIGITS = 4,
	CORE_TBL_DECIMAL_SCALE = 10000,
	CORE_TBL_MAX_ITEMS = 32,
};

#define CORE_TBL_FIELD_SEPARATOR " = "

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

/* An integer with no leading zeros and no "-0". */
OT_MUST_USE ot_err core_tbl_int(core_str value, int64_t *out);
/* A decimal with at most CORE_TBL_DECIMAL_DIGITS fraction digits, as value × CORE_TBL_DECIMAL_SCALE. */
OT_MUST_USE ot_err core_tbl_decimal(core_str value, int64_t *out);
/* The list getters take count from 1 to CORE_TBL_MAX_ITEMS, and write out only on OT_OK. */
/* Exactly count integers, separated by single spaces. */
OT_MUST_USE ot_err core_tbl_ints(core_str value, int64_t *out, int32_t count);
/* Exactly count decimals, separated by single spaces. */
OT_MUST_USE ot_err core_tbl_decimals(core_str value, int64_t *out, int32_t count);
/* Six lowercase hex digits, as 0xRRGGBB. */
OT_MUST_USE ot_err core_tbl_color(core_str value, uint32_t *out);
/* Exactly count colors, separated by single spaces. */
OT_MUST_USE ot_err core_tbl_colors(core_str value, uint32_t *out, int32_t count);
/* Exactly count names, separated by single spaces. */
OT_MUST_USE ot_err core_tbl_names(core_str value, core_str *out, int32_t count);
/* The number of values in a list whose length the file sets: one more than its
 * spaces, and OT_ERR_TBL_RANGE above CORE_TBL_MAX_ITEMS. */
OT_MUST_USE ot_err core_tbl_list_count(core_str value, int32_t *out);

#endif
