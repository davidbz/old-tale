#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "fuzz_target.h"

enum {
	SECTIONS = 32,
	FIELDS = 128,
};

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "tbl_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool inside(core_str str, const uint8_t *data, size_t size)
{
	const uint8_t *start = (const uint8_t *)str.ptr;
	return (bool)(str.len >= 0 && start >= data && start + str.len <= data + size);
}

static bool is_parse_error(ot_err err)
{
	switch (err) {
	case OT_ERR_TBL_SYNTAX:
	case OT_ERR_TBL_NUL:
	case OT_ERR_TBL_CR:
	case OT_ERR_TBL_NO_SECTION:
	case OT_ERR_TBL_DUPLICATE_SECTION:
	case OT_ERR_TBL_DUPLICATE_KEY:
	case OT_ERR_TBL_FULL:
		return true;
	case OT_OK:
	case OT_ERR_ARGS:
	case OT_ERR_PLATFORM:
	case OT_ERR_TBL_VALUE:
		return false;
	}
	abort();
}

static void check_tables(const core_tbl *tbl, const uint8_t *data, size_t size)
{
	int32_t fields = 0;
	for (int32_t s = 0; s < tbl->section_count; s++) {
		const core_tbl_section *section = &tbl->sections[s];
		if (section->first_field != fields || core_tbl_check_name(section->kind) != OT_OK ||
			!inside(section->kind, data, size)) {
			fail("sections are named and their fields follow each other", OT_OK);
		}
		fields += section->field_count;
	}
	if (fields != tbl->field_count) {
		fail("the sections hold every field", OT_OK);
	}
	for (int32_t f = 0; f < tbl->field_count; f++) {
		const core_tbl_field *field = &tbl->fields[f];
		if (core_tbl_check_name(field->key) != OT_OK || !inside(field->value, data, size) || field->value.len == 0) {
			fail("fields have a valid key and a value inside the input", OT_OK);
		}
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	core_tbl_section sections[SECTIONS];
	core_tbl_field fields[FIELDS];
	core_tbl tbl = { .sections = sections, .section_capacity = SECTIONS, .fields = fields, .field_capacity = FIELDS };
	int32_t error_line = 0;
	const ot_err err = core_tbl_parse((const char *)data, (int32_t)size, &tbl, &error_line);
	if (err == OT_OK) {
		check_tables(&tbl, data, size);
		return 0;
	}
	if (!is_parse_error(err)) {
		fail("the parser returns only its own errors", err);
	}
	if (tbl.section_count != 0 || tbl.field_count != 0) {
		fail("an error leaves the table empty", err);
	}
	if (error_line < 1 || (size_t)error_line > size + 1) {
		fail("an error names a line of the input", err);
	}
	return 0;
}
