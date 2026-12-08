#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "core/tbl.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

static const char *const k_palette_keys[] = { "version" };
static const char *const k_ramp_keys[] = { "shades", "faction" };
static const char *const k_faction_keys[] = { "shades" };

enum {
	PALETTE_VERSION = 1,
	TRANSPARENT_RGB = 0x000000,
	WHOLE_FILE_LINE = 1,
	LARGEST_PALETTE_SECTIONS = 1 + CORE_PALETTE_MAX_RAMPS + CORE_PALETTE_MAX_FACTIONS,
	TABLE_SECTIONS = LARGEST_PALETTE_SECTIONS + 1,
	TABLE_FIELDS = TABLE_SECTIONS * COUNT(k_ramp_keys),
	FILE_COLORS = (CORE_PALETTE_MAX_RAMPS + CORE_PALETTE_MAX_FACTIONS) * CORE_PALETTE_SHADES,
};

typedef struct loader {
	const core_tbl *tbl;
	core_palette *palette;
	int32_t line;
	bool has_palette_section;
	const core_tbl_field *faction_key;
	int32_t faction_ramp;
	int32_t faction_count;
	core_str faction_name[CORE_PALETTE_MAX_FACTIONS];
	uint32_t faction_shades[CORE_PALETTE_MAX_FACTIONS][CORE_PALETTE_SHADES];
	int32_t file_color_count;
	uint32_t file_color[FILE_COLORS];
} loader;

typedef ot_err (*section_loader)(loader *l, const core_tbl_section *section);

typedef struct section_schema {
	const char *kind;
	const char *const *keys;
	section_loader load;
	int32_t key_count;
	bool named;
} section_schema;

static const core_tbl_field *find_field(const loader *l, const core_tbl_section *section, const char *key)
{
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		if (core_str_eq(l->tbl->fields[i].key, key)) {
			return &l->tbl->fields[i];
		}
	}
	return NULL;
}

static uint32_t *ramp_shades(core_palette *palette, int32_t ramp)
{
	return &palette->color[CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * ramp)];
}

static bool in_file(const loader *l, uint32_t color)
{
	for (int32_t i = 0; i < l->file_color_count; i++) {
		if (l->file_color[i] == color) {
			return true;
		}
	}
	return false;
}

static OT_MUST_USE ot_err read_shades(loader *l, const core_tbl_field *field, uint32_t *out)
{
	l->line = field->line;
	uint32_t shades[CORE_PALETTE_SHADES];
	const ot_err err = core_tbl_colors(field->value, shades, CORE_PALETTE_SHADES);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t s = 0; s < CORE_PALETTE_SHADES; s++) {
		if (shades[s] == TRANSPARENT_RGB || in_file(l, shades[s])) {
			return OT_ERR_PALETTE_COLOR;
		}
		assert(l->file_color_count < FILE_COLORS);
		l->file_color[l->file_color_count] = shades[s];
		l->file_color_count++;
		out[s] = shades[s];
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_header(loader *l, const core_tbl_section *section)
{
	const core_tbl_field *version = find_field(l, section, "version");
	if (version == NULL) {
		return OT_ERR_PALETTE_MISSING_KEY;
	}
	l->line = version->line;
	int64_t number = 0;
	const ot_err err = core_tbl_int(version->value, &number);
	if (err != OT_OK) {
		return err;
	}
	if (number != PALETTE_VERSION) {
		return OT_ERR_PALETTE_VERSION;
	}
	l->has_palette_section = true;
	return OT_OK;
}

static OT_MUST_USE ot_err note_faction_ramp(loader *l, const core_tbl_field *faction, int32_t ramp)
{
	l->line = faction->line;
	const ot_err err = core_tbl_check_name(faction->value);
	if (err != OT_OK) {
		return err;
	}
	if (l->faction_key != NULL) {
		return OT_ERR_PALETTE_FACTION;
	}
	l->faction_key = faction;
	l->faction_ramp = ramp;
	return OT_OK;
}

static OT_MUST_USE ot_err load_ramp(loader *l, const core_tbl_section *section)
{
	core_palette *palette = l->palette;
	if (palette->ramp_count == CORE_PALETTE_MAX_RAMPS) {
		return OT_ERR_PALETTE_FULL;
	}
	const core_tbl_field *shades = find_field(l, section, "shades");
	const core_tbl_field *faction = find_field(l, section, "faction");
	const bool has_shades = (bool)(shades != NULL);
	const bool has_faction = (bool)(faction != NULL);
	if (has_shades == has_faction) {
		return OT_ERR_PALETTE_RAMP;
	}
	const int32_t i = palette->ramp_count;
	const ot_err err = has_shades ? read_shades(l, shades, ramp_shades(palette, i)) : note_faction_ramp(l, faction, i);
	if (err != OT_OK) {
		return err;
	}
	palette->ramp_name[i] = section->name;
	palette->ramp_count++;
	palette->color_count += CORE_PALETTE_SHADES;
	return OT_OK;
}

static OT_MUST_USE ot_err load_faction(loader *l, const core_tbl_section *section)
{
	if (l->faction_count == CORE_PALETTE_MAX_FACTIONS) {
		return OT_ERR_PALETTE_FULL;
	}
	const core_tbl_field *shades = find_field(l, section, "shades");
	if (shades == NULL) {
		return OT_ERR_PALETTE_MISSING_KEY;
	}
	const int32_t i = l->faction_count;
	const ot_err err = read_shades(l, shades, l->faction_shades[i]);
	if (err != OT_OK) {
		return err;
	}
	l->faction_name[i] = section->name;
	l->faction_count++;
	return OT_OK;
}

static const section_schema k_schemas[] = {
	{ "palette", k_palette_keys, load_header, COUNT(k_palette_keys), false },
	{ "ramp", k_ramp_keys, load_ramp, COUNT(k_ramp_keys), true },
	{ "faction", k_faction_keys, load_faction, COUNT(k_faction_keys), true },
};

static const section_schema *find_schema(core_str kind)
{
	for (int32_t i = 0; i < COUNT(k_schemas); i++) {
		if (core_str_eq(kind, k_schemas[i].kind)) {
			return &k_schemas[i];
		}
	}
	return NULL;
}

static bool is_key(const section_schema *schema, core_str key)
{
	for (int32_t i = 0; i < schema->key_count; i++) {
		if (core_str_eq(key, schema->keys[i])) {
			return true;
		}
	}
	return false;
}

static OT_MUST_USE ot_err load_section(loader *l, const core_tbl_section *section)
{
	l->line = section->line;
	const section_schema *schema = find_schema(section->kind);
	if (schema == NULL) {
		return OT_ERR_PALETTE_UNKNOWN_SECTION;
	}
	if ((bool)(section->name.len > 0) != schema->named) {
		return OT_ERR_PALETTE_SECTION_NAME;
	}
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		if (!is_key(schema, l->tbl->fields[i].key)) {
			l->line = l->tbl->fields[i].line;
			return OT_ERR_PALETTE_UNKNOWN_KEY;
		}
	}
	return schema->load(l, section);
}

static OT_MUST_USE ot_err paint_faction_ramp(loader *l)
{
	if (l->faction_key == NULL) {
		return OT_ERR_PALETTE_FACTION;
	}
	l->line = l->faction_key->line;
	for (int32_t f = 0; f < l->faction_count; f++) {
		if (!core_str_same(l->faction_name[f], l->faction_key->value)) {
			continue;
		}
		uint32_t *shades = ramp_shades(l->palette, l->faction_ramp);
		for (int32_t s = 0; s < CORE_PALETTE_SHADES; s++) {
			shades[s] = l->faction_shades[f][s];
		}
		return OT_OK;
	}
	return OT_ERR_PALETTE_UNKNOWN_FACTION;
}

static OT_MUST_USE ot_err load_sections(loader *l)
{
	for (int32_t i = 0; i < l->tbl->section_count; i++) {
		const ot_err err = load_section(l, &l->tbl->sections[i]);
		if (err != OT_OK) {
			return err;
		}
	}
	l->line = WHOLE_FILE_LINE;
	if (!l->has_palette_section) {
		return OT_ERR_PALETTE_NO_PALETTE_SECTION;
	}
	return paint_faction_ramp(l);
}

ot_err core_palette_load(const char *text, int32_t len, core_palette *out, int32_t *error_line)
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
	core_palette palette = { .color_count = CORE_PALETTE_FIRST_RAMP_COLOR };
	palette.color[CORE_PALETTE_TRANSPARENT] = TRANSPARENT_RGB;
	loader l = { .tbl = &tbl, .palette = &palette, .line = WHOLE_FILE_LINE };
	err = load_sections(&l);
	if (err != OT_OK) {
		*error_line = l.line;
		return err;
	}
	*out = palette;
	return OT_OK;
}
