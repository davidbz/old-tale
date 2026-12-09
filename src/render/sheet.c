#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "render/sheet.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

static const char *const k_point_kinds[] = {
	[REN_POINT_MOUNT] = "mount",
	[REN_POINT_MUZZLE] = "muzzle",
	[REN_POINT_FIRE] = "fire",
	[REN_POINT_SMOKE] = "smoke",
};

enum {
	SHEET_VERSION = 1,
	ONE_DIRECTION = 1,
	WHOLE_FILE_LINE = 1,
	DIRECTION_KEY_LEN = 3,
	DECIMAL_BASE = 10,
	SHEET_KEYS = 5,
	POINT_KEYS = 1 + REN_MAX_DIRECTIONS,
	TABLE_SECTIONS = 1 + REN_MAX_POINTS + 1,
	TABLE_FIELDS = SHEET_KEYS + (REN_MAX_POINTS * POINT_KEYS) + 1,
};

typedef struct parser {
	const core_tbl *tbl;
	ren_grid *grid;
	int32_t line;
} parser;

static const core_tbl_field *find_field(const parser *p, const core_tbl_section *section, const char *key)
{
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		if (core_str_eq(p->tbl->fields[i].key, key)) {
			return &p->tbl->fields[i];
		}
	}
	return NULL;
}

static OT_MUST_USE ot_err read_ints(
	parser *p, const core_tbl_section *section, const char *key, int64_t *out, int32_t count)
{
	const core_tbl_field *field = find_field(p, section, key);
	if (field == NULL) {
		p->line = section->line;
		return OT_ERR_SHEET_MISSING_KEY;
	}
	p->line = field->line;
	return core_tbl_ints(field->value, out, count);
}

static OT_MUST_USE ot_err read_bounded(
	parser *p, const core_tbl_section *section, const char *key, int64_t low, int64_t high, int32_t *out, int32_t count)
{
	int64_t values[REN_AXES];
	const ot_err err = read_ints(p, section, key, values, count);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t i = 0; i < count; i++) {
		if (values[i] < low || values[i] > high) {
			return OT_ERR_SHEET_RANGE;
		}
		out[i] = (int32_t)values[i];
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_sheet_section(parser *p, const core_tbl_section *section)
{
	static const char *const k_keys[] = { "version", "directions", "frames", "cell", "anchor" };
	_Static_assert(COUNT(k_keys) == SHEET_KEYS, "every [sheet] key is counted");
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		bool known = false;
		for (int32_t k = 0; k < SHEET_KEYS; k++) {
			known = (bool)(known || core_str_eq(p->tbl->fields[i].key, k_keys[k]));
		}
		if (!known) {
			p->line = p->tbl->fields[i].line;
			return OT_ERR_SHEET_UNKNOWN_KEY;
		}
	}
	int64_t version = 0;
	ot_err err = read_ints(p, section, "version", &version, 1);
	if (err != OT_OK) {
		return err;
	}
	if (version != SHEET_VERSION) {
		return OT_ERR_SHEET_VERSION;
	}
	int64_t directions = 0;
	err = read_ints(p, section, "directions", &directions, 1);
	if (err != OT_OK) {
		return err;
	}
	if (directions != ONE_DIRECTION && directions != REN_MAX_DIRECTIONS) {
		return OT_ERR_SHEET_DIRECTIONS;
	}
	ren_grid *grid = p->grid;
	grid->directions = (int32_t)directions;
	err = read_bounded(p, section, "frames", 1, REN_MAX_FRAMES, &grid->frames, 1);
	if (err != OT_OK) {
		return err;
	}
	err = read_bounded(p, section, "cell", 1, REN_MAX_CELL_SIDE, grid->cell, REN_AXES);
	if (err != OT_OK) {
		return err;
	}
	return read_bounded(p, section, "anchor", -REN_MAX_CELL_SIDE, REN_MAX_CELL_SIDE, grid->anchor, REN_AXES);
}

static bool is_direction_key(core_str key, int32_t directions)
{
	if (key.len != DIRECTION_KEY_LEN || key.ptr[0] != 'd') {
		return false;
	}
	const char tens = key.ptr[1];
	const char ones = key.ptr[2];
	if (tens < '0' || tens > '9' || ones < '0' || ones > '9') {
		return false;
	}
	return (bool)((((tens - '0') * DECIMAL_BASE) + (ones - '0')) < directions);
}

static OT_MUST_USE ot_err read_kind(parser *p, const core_tbl_section *section, ren_point_kind *out)
{
	const core_tbl_field *field = find_field(p, section, "kind");
	if (field == NULL) {
		p->line = section->line;
		return OT_ERR_SHEET_MISSING_KEY;
	}
	p->line = field->line;
	for (int32_t k = 0; k < COUNT(k_point_kinds); k++) {
		if (core_str_eq(field->value, k_point_kinds[k])) {
			*out = (ren_point_kind)k;
			return OT_OK;
		}
	}
	return OT_ERR_SHEET_UNKNOWN_POINT_KIND;
}

static OT_MUST_USE ot_err read_point(parser *p, const core_tbl_section *section)
{
	ren_grid *grid = p->grid;
	p->line = section->line;
	if (grid->point_count == REN_MAX_POINTS) {
		return OT_ERR_SHEET_FULL;
	}
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		const core_str key = p->tbl->fields[i].key;
		if (!core_str_eq(key, "kind") && !is_direction_key(key, grid->directions)) {
			p->line = p->tbl->fields[i].line;
			return OT_ERR_SHEET_UNKNOWN_KEY;
		}
	}
	ren_point *point = &grid->point[grid->point_count];
	point->name = section->name;
	const ot_err err = read_kind(p, section, &point->kind);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t d = 0; d < grid->directions; d++) {
		const char key[] = { 'd', (char)('0' + (d / DECIMAL_BASE)), (char)('0' + (d % DECIMAL_BASE)), '\0' };
		int32_t offset[REN_AXES];
		const ot_err offset_err =
			read_bounded(p, section, key, -REN_MAX_CELL_SIDE, REN_MAX_CELL_SIDE, offset, REN_AXES);
		if (offset_err != OT_OK) {
			return offset_err;
		}
		point->offset[d][0] = (int16_t)offset[0];
		point->offset[d][1] = (int16_t)offset[1];
	}
	grid->point_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err read_sections(parser *p)
{
	const core_tbl_section *sheet = NULL;
	for (int32_t i = 0; i < p->tbl->section_count; i++) {
		const core_tbl_section *section = &p->tbl->sections[i];
		p->line = section->line;
		const bool is_sheet = core_str_eq(section->kind, "sheet");
		if (!is_sheet && !core_str_eq(section->kind, "point")) {
			return OT_ERR_SHEET_UNKNOWN_SECTION;
		}
		if ((bool)(section->name.len > 0) == is_sheet) {
			return OT_ERR_SHEET_SECTION_NAME;
		}
		sheet = is_sheet ? section : sheet;
	}
	p->line = WHOLE_FILE_LINE;
	if (sheet == NULL) {
		return OT_ERR_SHEET_MISSING_SECTION;
	}
	ot_err err = read_sheet_section(p, sheet);
	for (int32_t i = 0; err == OT_OK && i < p->tbl->section_count; i++) {
		if (&p->tbl->sections[i] != sheet) {
			err = read_point(p, &p->tbl->sections[i]);
		}
	}
	return err;
}

ot_err ren_grid_parse(const char *text, int32_t len, ren_grid *out, int32_t *error_line)
{
	core_tbl_section sections[TABLE_SECTIONS];
	core_tbl_field fields[TABLE_FIELDS];
	core_tbl tbl = {
		.sections = sections,
		.section_capacity = TABLE_SECTIONS,
		.fields = fields,
		.field_capacity = TABLE_FIELDS,
	};
	ot_err err = core_tbl_parse(text, len, &tbl, error_line);
	if (err != OT_OK) {
		return err;
	}
	ren_grid grid = { 0 };
	parser p = { .tbl = &tbl, .grid = &grid, .line = WHOLE_FILE_LINE };
	err = read_sections(&p);
	if (err != OT_OK) {
		*error_line = p.line;
		return err;
	}
	*out = grid;
	return OT_OK;
}
