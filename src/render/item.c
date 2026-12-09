#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "render/sheet.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

enum {
	ITEM_VERSION = 1,
	WHOLE_FILE_LINE = 1,
	NOT_FOUND = -1,
	TABLE_SECTIONS = 1 + REN_MAX_VARIANTS + REN_MAX_LAYERS + REN_MAX_ANIMATIONS + 1,
	TABLE_FIELDS = (TABLE_SECTIONS * REN_MAX_LAYERS) + 1,
};

static const char *const k_item_keys[] = { "version", "variants" };
static const char *const k_layer_keys[] = { "parent", "mount" };
static const char *const k_animation_keys[] = { "frame_ms", "loop" };

typedef struct section_schema {
	const char *kind;
	const char *const *keys;
	int32_t key_count;
} section_schema;

static const section_schema k_schemas[] = {
	{ "item", k_item_keys, COUNT(k_item_keys) },
	{ "layer", k_layer_keys, COUNT(k_layer_keys) },
	{ "animation", k_animation_keys, COUNT(k_animation_keys) },
	{ "variant", NULL, 0 },
};

typedef struct drawn_layer {
	const core_tbl_field *key;
	int32_t animation_count;
	int32_t animation[CORE_TBL_MAX_ITEMS];
} drawn_layer;

typedef struct parser {
	const core_tbl *tbl;
	ren_manifest *manifest;
	int32_t line;
	const core_tbl_section *item;
	const core_tbl_field *variants;
	const core_tbl_section *layer_section[REN_MAX_LAYERS];
	drawn_layer drawn[REN_MAX_VARIANTS][REN_MAX_LAYERS];
	bool has_section[REN_MAX_VARIANTS];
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

static int32_t find_name(const core_str *names, int32_t count, core_str name)
{
	for (int32_t i = 0; i < count; i++) {
		if (core_str_same(names[i], name)) {
			return i;
		}
	}
	return NOT_FOUND;
}

static int32_t find_layer(const ren_manifest *manifest, core_str name)
{
	for (int32_t i = 0; i < manifest->layer_count; i++) {
		if (core_str_same(manifest->layer[i].name, name)) {
			return i;
		}
	}
	return NOT_FOUND;
}

static int32_t find_animation(const ren_manifest *manifest, core_str name)
{
	for (int32_t i = 0; i < manifest->animation_count; i++) {
		if (core_str_same(manifest->animation[i].name, name)) {
			return i;
		}
	}
	return NOT_FOUND;
}

static OT_MUST_USE ot_err require(
	parser *p, const core_tbl_section *section, const char *key, const core_tbl_field **out)
{
	*out = find_field(p, section, key);
	p->line = *out == NULL ? section->line : (*out)->line;
	return *out == NULL ? OT_ERR_SHEET_MISSING_KEY : OT_OK;
}

static OT_MUST_USE ot_err check_section(parser *p, const core_tbl_section *section)
{
	p->line = section->line;
	const section_schema *schema = NULL;
	for (int32_t s = 0; s < COUNT(k_schemas); s++) {
		schema = core_str_eq(section->kind, k_schemas[s].kind) ? &k_schemas[s] : schema;
	}
	if (schema == NULL) {
		return OT_ERR_SHEET_UNKNOWN_SECTION;
	}
	const bool is_item = (bool)(schema == &k_schemas[0]);
	if ((bool)(section->name.len > 0) == is_item) {
		return OT_ERR_SHEET_SECTION_NAME;
	}
	p->item = is_item ? section : p->item;
	if (schema->keys == NULL) {
		return OT_OK;
	}
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		bool known = false;
		for (int32_t k = 0; k < schema->key_count; k++) {
			known = (bool)(known || core_str_eq(p->tbl->fields[i].key, schema->keys[k]));
		}
		if (!known) {
			p->line = p->tbl->fields[i].line;
			return OT_ERR_SHEET_UNKNOWN_KEY;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err add_layer(parser *p, const core_tbl_section *section)
{
	ren_manifest *manifest = p->manifest;
	if (manifest->layer_count == REN_MAX_LAYERS) {
		return OT_ERR_SHEET_FULL;
	}
	if (core_str_eq(section->name, "none")) {
		return OT_ERR_SHEET_LAYER;
	}
	manifest->layer[manifest->layer_count] = (ren_layer){ .name = section->name, .parent = REN_NO_PARENT };
	p->layer_section[manifest->layer_count] = section;
	manifest->layer_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err link_layer(parser *p, int32_t index)
{
	const core_tbl_section *section = p->layer_section[index];
	ren_layer *layer = &p->manifest->layer[index];
	const core_tbl_field *parent = NULL;
	ot_err err = require(p, section, "parent", &parent);
	err = err == OT_OK ? core_tbl_check_name(parent->value) : err;
	if (err != OT_OK) {
		return err;
	}
	const bool has_parent = (bool)!core_str_eq(parent->value, "none");
	layer->parent = has_parent ? find_layer(p->manifest, parent->value) : REN_NO_PARENT;
	if (has_parent && layer->parent == NOT_FOUND) {
		return OT_ERR_SHEET_LAYER;
	}
	const core_tbl_field *mount = find_field(p, section, "mount");
	if (!has_parent) {
		p->line = mount == NULL ? p->line : mount->line;
		return mount == NULL ? OT_OK : OT_ERR_SHEET_LAYER;
	}
	err = require(p, section, "mount", &mount);
	if (err != OT_OK) {
		return err;
	}
	layer->mount = mount->value;
	return core_tbl_check_name(mount->value);
}

static bool ends_at_none(const ren_manifest *manifest, int32_t layer)
{
	for (int32_t step = 0; layer != REN_NO_PARENT && step < manifest->layer_count; step++) {
		layer = manifest->layer[layer].parent;
	}
	return (bool)(layer == REN_NO_PARENT);
}

static OT_MUST_USE ot_err link_layers(parser *p)
{
	const ren_manifest *manifest = p->manifest;
	for (int32_t i = 0; i < manifest->layer_count; i++) {
		const ot_err err = link_layer(p, i);
		if (err != OT_OK) {
			return err;
		}
	}
	for (int32_t i = 0; i < manifest->layer_count; i++) {
		if (!ends_at_none(manifest, i)) {
			p->line = p->layer_section[i]->line;
			return OT_ERR_SHEET_LAYER;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_frame_ms(parser *p, const core_tbl_section *section, ren_animation *animation)
{
	const core_tbl_field *field = NULL;
	ot_err err = require(p, section, "frame_ms", &field);
	if (err == OT_OK) {
		err = core_tbl_list_count(field->value, &animation->frames);
	}
	int64_t frame_ms[CORE_TBL_MAX_ITEMS];
	if (err == OT_OK) {
		err = core_tbl_ints(field->value, frame_ms, animation->frames);
	}
	if (err != OT_OK) {
		return err;
	}
	for (int32_t f = 0; f < animation->frames; f++) {
		if (frame_ms[f] < 1 || frame_ms[f] > INT32_MAX) {
			return OT_ERR_SHEET_RANGE;
		}
		animation->frame_ms[f] = (int32_t)frame_ms[f];
	}
	return OT_OK;
}

static OT_MUST_USE ot_err add_animation(parser *p, const core_tbl_section *section)
{
	ren_manifest *manifest = p->manifest;
	if (manifest->animation_count == REN_MAX_ANIMATIONS) {
		return OT_ERR_SHEET_FULL;
	}
	ren_animation *animation = &manifest->animation[manifest->animation_count];
	animation->name = section->name;
	ot_err err = read_frame_ms(p, section, animation);
	if (err != OT_OK) {
		return err;
	}
	const core_tbl_field *loop = NULL;
	int64_t value = 0;
	err = require(p, section, "loop", &loop);
	if (err == OT_OK) {
		err = core_tbl_int(loop->value, &value);
	}
	if (err != OT_OK) {
		return err;
	}
	if (value != 0 && value != 1) {
		return OT_ERR_SHEET_RANGE;
	}
	animation->loop = (bool)(value == 1);
	manifest->animation_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err read_item(parser *p)
{
	p->line = WHOLE_FILE_LINE;
	if (p->item == NULL) {
		return OT_ERR_SHEET_MISSING_SECTION;
	}
	const core_tbl_field *field = NULL;
	int64_t version = 0;
	ot_err err = require(p, p->item, "version", &field);
	if (err == OT_OK) {
		err = core_tbl_int(field->value, &version);
	}
	if (err != OT_OK) {
		return err;
	}
	if (version != ITEM_VERSION) {
		return OT_ERR_SHEET_VERSION;
	}
	ren_manifest *manifest = p->manifest;
	err = require(p, p->item, "variants", &p->variants);
	if (err == OT_OK) {
		err = core_tbl_list_count(p->variants->value, &manifest->variant_count);
	}
	if (err == OT_OK) {
		err = core_tbl_names(p->variants->value, manifest->variant, manifest->variant_count);
	}
	for (int32_t v = 0; err == OT_OK && v < manifest->variant_count; v++) {
		err = find_name(manifest->variant, v, manifest->variant[v]) == NOT_FOUND ? OT_OK : OT_ERR_SHEET_VARIANT;
	}
	return err;
}

static OT_MUST_USE ot_err read_drawn_layer(parser *p, const core_tbl_field *field, drawn_layer *drawn)
{
	p->line = field->line;
	core_str names[CORE_TBL_MAX_ITEMS];
	ot_err err = core_tbl_list_count(field->value, &drawn->animation_count);
	if (err == OT_OK) {
		err = core_tbl_names(field->value, names, drawn->animation_count);
	}
	for (int32_t a = 0; err == OT_OK && a < drawn->animation_count; a++) {
		drawn->animation[a] = find_animation(p->manifest, names[a]);
		const bool repeated = (bool)(find_name(names, a, names[a]) != NOT_FOUND);
		err = drawn->animation[a] == NOT_FOUND || repeated ? OT_ERR_SHEET_ANIMATION : OT_OK;
	}
	drawn->key = field;
	return err;
}

static OT_MUST_USE ot_err read_variant(parser *p, const core_tbl_section *section)
{
	const ren_manifest *manifest = p->manifest;
	const int32_t v = find_name(manifest->variant, manifest->variant_count, section->name);
	if (v == NOT_FOUND) {
		return OT_ERR_SHEET_VARIANT;
	}
	p->has_section[v] = true;
	for (int32_t i = section->first_field; i < section->first_field + section->field_count; i++) {
		const core_tbl_field *field = &p->tbl->fields[i];
		const int32_t layer = find_layer(manifest, field->key);
		if (layer == NOT_FOUND) {
			p->line = field->line;
			return OT_ERR_SHEET_UNKNOWN_KEY;
		}
		const ot_err err = read_drawn_layer(p, field, &p->drawn[v][layer]);
		if (err != OT_OK) {
			return err;
		}
	}
	return section->field_count == 0 ? OT_ERR_SHEET_VARIANT : OT_OK;
}

static OT_MUST_USE ot_err list_sheets(parser *p, int32_t v)
{
	ren_manifest *manifest = p->manifest;
	p->line = p->variants->line;
	if (!p->has_section[v]) {
		return OT_ERR_SHEET_VARIANT;
	}
	for (int32_t layer = 0; layer < manifest->layer_count; layer++) {
		const drawn_layer *drawn = &p->drawn[v][layer];
		const int32_t parent = manifest->layer[layer].parent;
		if (drawn->key != NULL && parent != REN_NO_PARENT && p->drawn[v][parent].key == NULL) {
			p->line = drawn->key->line;
			return OT_ERR_SHEET_LAYER;
		}
		for (int32_t a = 0; a < drawn->animation_count; a++) {
			if (manifest->sheet_count == REN_MAX_SHEETS) {
				return OT_ERR_SHEET_FULL;
			}
			manifest->sheet[manifest->sheet_count] =
				(ren_sheet_key){ .variant = v, .layer = layer, .animation = drawn->animation[a] };
			manifest->sheet_count++;
		}
	}
	return OT_OK;
}

typedef ot_err (*section_reader)(parser *p, const core_tbl_section *section);

static OT_MUST_USE ot_err read_kind(parser *p, const char *kind, section_reader read)
{
	for (int32_t i = 0; i < p->tbl->section_count; i++) {
		const core_tbl_section *section = &p->tbl->sections[i];
		p->line = section->line;
		const ot_err err = core_str_eq(section->kind, kind) ? read(p, section) : OT_OK;
		if (err != OT_OK) {
			return err;
		}
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_sections(parser *p)
{
	ot_err err = OT_OK;
	for (int32_t i = 0; err == OT_OK && i < p->tbl->section_count; i++) {
		err = check_section(p, &p->tbl->sections[i]);
	}
	err = err == OT_OK ? read_kind(p, "layer", add_layer) : err;
	err = err == OT_OK ? link_layers(p) : err;
	err = err == OT_OK ? read_kind(p, "animation", add_animation) : err;
	err = err == OT_OK ? read_item(p) : err;
	err = err == OT_OK ? read_kind(p, "variant", read_variant) : err;
	for (int32_t v = 0; err == OT_OK && v < p->manifest->variant_count; v++) {
		err = list_sheets(p, v);
	}
	return err;
}

ot_err ren_manifest_parse(const char *text, int32_t len, ren_manifest *out, int32_t *error_line)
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
	static const ren_manifest k_empty = { 0 };
	ren_manifest manifest = k_empty;
	parser p = { .tbl = &tbl, .manifest = &manifest, .line = WHOLE_FILE_LINE };
	err = read_sections(&p);
	if (err != OT_OK) {
		*error_line = p.line;
		return err;
	}
	*out = manifest;
	return OT_OK;
}

static bool draws_layer(const ren_manifest *manifest, int32_t variant, int32_t layer)
{
	for (int32_t s = 0; s < manifest->sheet_count; s++) {
		if (manifest->sheet[s].variant == variant && manifest->sheet[s].layer == layer) {
			return true;
		}
	}
	return false;
}

static bool has_mount(const ren_grid *grid, core_str name)
{
	for (int32_t i = 0; i < grid->point_count; i++) {
		if (grid->point[i].kind == REN_POINT_MOUNT && core_str_same(grid->point[i].name, name)) {
			return true;
		}
	}
	return false;
}

static OT_MUST_USE ot_err check_sheet(const ren_manifest *manifest, const ren_grid *grid, int32_t s)
{
	const ren_sheet_key key = manifest->sheet[s];
	if (grid[s].frames != manifest->animation[key.animation].frames) {
		return OT_ERR_SHEET_FRAMES;
	}
	if (grid[s].directions != grid[0].directions) {
		return OT_ERR_SHEET_DIRECTIONS;
	}
	for (int32_t child = 0; child < manifest->layer_count; child++) {
		const ren_layer *layer = &manifest->layer[child];
		if (layer->parent == key.layer && draws_layer(manifest, key.variant, child) &&
			!has_mount(&grid[s], layer->mount)) {
			return OT_ERR_SHEET_MOUNT;
		}
	}
	return OT_OK;
}

ot_err ren_item_check(const ren_manifest *manifest, const ren_grid *grid, int32_t *sheet)
{
	for (int32_t s = 0; s < manifest->sheet_count; s++) {
		const ot_err err = check_sheet(manifest, grid, s);
		if (err != OT_OK) {
			*sheet = s;
			return err;
		}
	}
	return OT_OK;
}
