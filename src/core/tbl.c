#include "core/tbl.h"

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"

enum {
	FIELD_SEPARATOR_LEN = 3,
	MIN_HEADER_LEN = 2,
};

static const char k_field_separator[] = " = ";

static core_str str_slice(core_str str, int32_t start, int32_t end)
{
	assert(start >= 0 && start <= end && end <= str.len);
	return (core_str){ .ptr = str.ptr + start, .len = end - start };
}

static bool str_same(core_str a, core_str b)
{
	return (bool)(a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0));
}

bool core_str_eq(core_str str, const char *literal)
{
	const size_t len = strlen(literal);
	return (bool)((size_t)str.len == len && (len == 0 || memcmp(str.ptr, literal, len) == 0));
}

static bool is_name_char(char c)
{
	return (bool)((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_');
}

ot_err core_tbl_name(core_str value)
{
	if (value.len == 0) {
		return OT_ERR_TBL_VALUE;
	}
	for (int32_t i = 0; i < value.len; i++) {
		if (!is_name_char(value.ptr[i])) {
			return OT_ERR_TBL_VALUE;
		}
	}
	return OT_OK;
}

static int32_t find_char(core_str str, char c)
{
	for (int32_t i = 0; i < str.len; i++) {
		if (str.ptr[i] == c) {
			return i;
		}
	}
	return -1;
}

static OT_MUST_USE ot_err parse_header(core_str line, core_tbl_section *out)
{
	if (line.len < MIN_HEADER_LEN || line.ptr[0] != '[' || line.ptr[line.len - 1] != ']') {
		return OT_ERR_TBL_SYNTAX;
	}
	const core_str inner = str_slice(line, 1, line.len - 1);
	const int32_t space = find_char(inner, ' ');
	core_str kind = inner;
	core_str name = { .ptr = inner.ptr + inner.len, .len = 0 };
	if (space >= 0) {
		kind = str_slice(inner, 0, space);
		name = str_slice(inner, space + 1, inner.len);
		if (core_tbl_name(name) != OT_OK) {
			return OT_ERR_TBL_SYNTAX;
		}
	}
	if (core_tbl_name(kind) != OT_OK) {
		return OT_ERR_TBL_SYNTAX;
	}
	*out = (core_tbl_section){ .kind = kind, .name = name };
	return OT_OK;
}

static OT_MUST_USE ot_err parse_field(core_str line, core_tbl_field *out)
{
	int32_t key_end = 0;
	while (key_end < line.len && is_name_char(line.ptr[key_end])) {
		key_end++;
	}
	const int32_t value_start = key_end + FIELD_SEPARATOR_LEN;
	if (key_end == 0 || value_start >= line.len) {
		return OT_ERR_TBL_SYNTAX;
	}
	if (memcmp(line.ptr + key_end, k_field_separator, FIELD_SEPARATOR_LEN) != 0) {
		return OT_ERR_TBL_SYNTAX;
	}
	const core_str value = str_slice(line, value_start, line.len);
	if (value.ptr[0] == ' ' || value.ptr[value.len - 1] == ' ') {
		return OT_ERR_TBL_SYNTAX;
	}
	*out = (core_tbl_field){ .key = str_slice(line, 0, key_end), .value = value };
	return OT_OK;
}

static OT_MUST_USE ot_err add_section(core_tbl *tbl, core_tbl_section section)
{
	for (int32_t i = 0; i < tbl->section_count; i++) {
		const core_tbl_section *seen = &tbl->sections[i];
		if (str_same(seen->kind, section.kind) && str_same(seen->name, section.name)) {
			return OT_ERR_TBL_DUPLICATE_SECTION;
		}
	}
	if (tbl->section_count == tbl->section_capacity) {
		return OT_ERR_TBL_FULL;
	}
	section.first_field = tbl->field_count;
	tbl->sections[tbl->section_count] = section;
	tbl->section_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err add_field(core_tbl *tbl, core_tbl_field field)
{
	if (tbl->section_count == 0) {
		return OT_ERR_TBL_NO_SECTION;
	}
	core_tbl_section *section = &tbl->sections[tbl->section_count - 1];
	for (int32_t i = section->first_field; i < tbl->field_count; i++) {
		if (str_same(tbl->fields[i].key, field.key)) {
			return OT_ERR_TBL_DUPLICATE_KEY;
		}
	}
	if (tbl->field_count == tbl->field_capacity) {
		return OT_ERR_TBL_FULL;
	}
	tbl->fields[tbl->field_count] = field;
	tbl->field_count++;
	section->field_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err parse_line(core_tbl *tbl, core_str line, int32_t line_number)
{
	for (int32_t i = 0; i < line.len; i++) {
		if (line.ptr[i] == '\0') {
			return OT_ERR_TBL_NUL;
		}
		if (line.ptr[i] == '\r') {
			return OT_ERR_TBL_CR;
		}
	}
	if (line.len == 0) {
		return OT_OK;
	}
	if (line.ptr[0] == '[') {
		core_tbl_section section;
		const ot_err err = parse_header(line, &section);
		if (err != OT_OK) {
			return err;
		}
		section.line = line_number;
		return add_section(tbl, section);
	}
	core_tbl_field field;
	const ot_err err = parse_field(line, &field);
	if (err != OT_OK) {
		return err;
	}
	field.line = line_number;
	return add_field(tbl, field);
}

ot_err core_tbl_parse(const char *text, int32_t len, core_tbl *tbl, int32_t *error_line)
{
	assert(text != NULL || len == 0);
	assert(len >= 0);
	tbl->section_count = 0;
	tbl->field_count = 0;
	const core_str all = { .ptr = text, .len = len };
	int32_t start = 0;
	int32_t line_number = 1;
	while (start < len) {
		const core_str rest = str_slice(all, start, len);
		const int32_t newline = find_char(rest, '\n');
		const int32_t end = newline < 0 ? len : start + newline;
		const ot_err err = parse_line(tbl, str_slice(all, start, end), line_number);
		if (err != OT_OK) {
			*error_line = line_number;
			return err;
		}
		start = end + 1;
		line_number++;
	}
	return OT_OK;
}
