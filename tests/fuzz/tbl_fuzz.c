#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "fuzz_target.h"

enum {
	SECTIONS = 16,
	FIELDS = 64,
	SENTINEL_LINE = -7,
	FIRST_PRINTABLE = 0x20,
	DELETE = 0x7f,
	COLOR_MAX = 0xffffff,
	INT_TEXT_SIZE = 24,
	SENTINEL_VALUE = 0x5a5a5a5a,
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
	case OT_ERR_TBL_RANGE:
	case OT_ERR_MODEL_UNKNOWN_SECTION:
	case OT_ERR_MODEL_SECTION_NAME:
	case OT_ERR_MODEL_UNKNOWN_KEY:
	case OT_ERR_MODEL_MISSING_KEY:
	case OT_ERR_MODEL_VERSION:
	case OT_ERR_MODEL_NO_MODEL_SECTION:
	case OT_ERR_MODEL_FULL:
	case OT_ERR_MODEL_UNKNOWN_POINT_KIND:
	case OT_ERR_MODEL_RANGE:
	case OT_ERR_MODEL_KEY_NOT_ALLOWED:
	case OT_ERR_MODEL_UNKNOWN_PATTERN:
	case OT_ERR_MODEL_FIRE_CAMO:
	case OT_ERR_MODEL_NO_PARTS:
	case OT_ERR_MODEL_UNKNOWN_SHAPE:
	case OT_ERR_MODEL_UNKNOWN_MATERIAL:
	case OT_ERR_MODEL_TRANSFORM:
	case OT_ERR_PALETTE_UNKNOWN_SECTION:
	case OT_ERR_PALETTE_SECTION_NAME:
	case OT_ERR_PALETTE_UNKNOWN_KEY:
	case OT_ERR_PALETTE_MISSING_KEY:
	case OT_ERR_PALETTE_VERSION:
	case OT_ERR_PALETTE_NO_PALETTE_SECTION:
	case OT_ERR_PALETTE_FULL:
	case OT_ERR_PALETTE_COLOR:
	case OT_ERR_PALETTE_RAMP:
	case OT_ERR_PALETTE_FACTION:
	case OT_ERR_PALETTE_UNKNOWN_FACTION:
	case OT_ERR_MODEL_UNKNOWN_RAMP:
	case OT_ERR_PNG_SAVE:
	case OT_ERR_PALETTE_NO_WEATHERING_RAMP:
	case OT_ERR_SHEET_GROUND:
	case OT_ERR_SHEET_POINTS:
	case OT_ERR_SHEET_TOO_LARGE:
	case OT_ERR_SHEET_SAVE:
	case OT_ERR_FILE_READ:
	case OT_ERR_FILE_RENAME:
	case OT_ERR_NO_MEMORY:
	case OT_ERR_CLOCK:
	case OT_ERR_LOG_LINE_TOO_LONG:
		return false;
	}
	abort();
}

static bool is_clean_value(core_str value)
{
	if (value.len == 0 || value.ptr[0] == ' ' || value.ptr[value.len - 1] == ' ') {
		return false;
	}
	for (int32_t i = 0; i < value.len; i++) {
		const unsigned char c = (unsigned char)value.ptr[i];
		if (c < FIRST_PRINTABLE || c == DELETE) {
			return false;
		}
	}
	return true;
}

static void check_section(
	const core_tbl_section *section, int32_t first_field, int32_t *line, const uint8_t *data, size_t size)
{
	const bool named = (bool)(core_tbl_check_name(section->kind) == OT_OK &&
		(section->name.len == 0 || core_tbl_check_name(section->name) == OT_OK));
	if (!named || !inside(section->kind, data, size) || !inside(section->name, data, size)) {
		fail("a section has a valid kind and name inside the input", OT_OK);
	}
	if (section->first_field != first_field || section->field_count < 0) {
		fail("the fields of each section follow the previous section's", OT_OK);
	}
	if (section->line <= *line) {
		fail("sections come in line order", OT_OK);
	}
	*line = section->line;
}

static void check_field(const core_tbl_field *field, int32_t *line, const uint8_t *data, size_t size)
{
	if (core_tbl_check_name(field->key) != OT_OK || !inside(field->key, data, size)) {
		fail("a field has a valid key inside the input", OT_OK);
	}
	if (!inside(field->value, data, size) || !is_clean_value(field->value)) {
		fail("a value is inside the input, not empty, and has no edge space or control byte", OT_OK);
	}
	if (field->line <= *line) {
		fail("fields come in line order", OT_OK);
	}
	*line = field->line;
}

static void check_getter(ot_err err)
{
	if (err != OT_OK && err != OT_ERR_TBL_VALUE && err != OT_ERR_TBL_RANGE) {
		fail("a getter returns only OT_OK, OT_ERR_TBL_VALUE, or OT_ERR_TBL_RANGE", err);
	}
}

static void check_colors(core_str value, int32_t count)
{
	uint32_t colors[CORE_TBL_MAX_ITEMS];
	const ot_err err = core_tbl_colors(value, colors, count);
	check_getter(err);
	for (int32_t i = 0; err == OT_OK && i < count; i++) {
		if (colors[i] > COLOR_MAX) {
			fail("a color fits in 24 bits", err);
		}
	}
}

static void check_int_and_decimal(core_str value)
{
	int64_t integer = SENTINEL_VALUE;
	int64_t decimal = SENTINEL_VALUE;
	const ot_err int_err = core_tbl_int(value, &integer);
	const ot_err decimal_err = core_tbl_decimal(value, &decimal);
	check_getter(int_err);
	check_getter(decimal_err);
	if ((int_err != OT_OK && integer != SENTINEL_VALUE) || (decimal_err != OT_OK && decimal != SENTINEL_VALUE)) {
		fail("a failed getter leaves its output untouched", int_err);
	}
	if (int_err != OT_OK) {
		return;
	}
	char printed[INT_TEXT_SIZE];
	(void)snprintf(printed, sizeof(printed), "%" PRId64, integer);
	if (strlen(printed) != (size_t)value.len || memcmp(printed, value.ptr, (size_t)value.len) != 0) {
		fail("an integer reads back as exactly its text", int_err);
	}
	if (decimal_err == OT_OK && decimal / CORE_TBL_DECIMAL_SCALE != integer) {
		fail("a whole decimal is the integer times the scale", decimal_err);
	}
}

static void check_value(core_str value)
{
	int64_t numbers[CORE_TBL_MAX_ITEMS];
	check_int_and_decimal(value);
	for (int32_t count = 1; count <= CORE_TBL_MAX_ITEMS; count++) {
		check_getter(core_tbl_ints(value, numbers, count));
		check_getter(core_tbl_decimals(value, numbers, count));
		check_colors(value, count);
	}
}

static void check_tables(const core_tbl *tbl, const uint8_t *data, size_t size)
{
	int32_t fields = 0;
	int32_t section_line = 0;
	for (int32_t s = 0; s < tbl->section_count; s++) {
		check_section(&tbl->sections[s], fields, &section_line, data, size);
		fields += tbl->sections[s].field_count;
	}
	if (fields != tbl->field_count) {
		fail("the sections hold every field", OT_OK);
	}
	int32_t field_line = 0;
	for (int32_t f = 0; f < tbl->field_count; f++) {
		check_field(&tbl->fields[f], &field_line, data, size);
		check_value(tbl->fields[f].value);
	}
}

static int32_t line_count(const uint8_t *data, size_t size)
{
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	return lines;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	core_tbl_section sections[SECTIONS];
	core_tbl_field fields[FIELDS];
	core_tbl tbl = { .sections = sections, .section_capacity = SECTIONS, .fields = fields, .field_capacity = FIELDS };
	int32_t error_line = SENTINEL_LINE;
	const ot_err err = core_tbl_parse((const char *)data, (int32_t)size, &tbl, &error_line);
	if (err == OT_OK) {
		if (error_line != SENTINEL_LINE) {
			fail("OT_OK leaves error_line untouched", err);
		}
		check_tables(&tbl, data, size);
		return 0;
	}
	if (!is_parse_error(err)) {
		fail("the parser returns only its own errors", err);
	}
	if (tbl.section_count != 0 || tbl.field_count != 0) {
		fail("an error leaves the table empty", err);
	}
	if (error_line < 1 || error_line > line_count(data, size)) {
		fail("an error names a line of the input", err);
	}
	return 0;
}
