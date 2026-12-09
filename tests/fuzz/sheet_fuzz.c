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
#include "render/sheet.h"

enum {
	SENTINEL_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	ONE_DIRECTION = 1,
	MAX_PNG_COLORS = 256,
};

static const char k_table_errors[] = "OT_ERR_TBL_";
static const char k_sheet_errors[] = "OT_ERR_SHEET_";
static const char k_png_errors[] = "OT_ERR_SHEET_PNG_";

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "sheet_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool starts_with(const char *text, const char *prefix)
{
	return (bool)(strncmp(text, prefix, strlen(prefix)) == 0);
}

static int32_t line_count(const uint8_t *data, size_t size)
{
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	return lines;
}

static bool is_untouched(const void *object, size_t size)
{
	const uint8_t *bytes = object;
	for (size_t i = 0; i < size; i++) {
		if (bytes[i] != UNTOUCHED_BYTE) {
			return false;
		}
	}
	return true;
}

static bool is_name_in(core_str name, const uint8_t *data, size_t size)
{
	const uint8_t *start = (const uint8_t *)name.ptr;
	const bool inside = (bool)(name.len > 0 && start >= data && start + name.len <= data + size);
	return (bool)(inside && core_tbl_check_name(name) == OT_OK);
}

static bool in_cell_range(int32_t value, int32_t low)
{
	return (bool)(value >= low && value <= REN_MAX_CELL_SIDE);
}

static void check_grid(const ren_grid *grid, const uint8_t *data, size_t size)
{
	if (grid->directions != ONE_DIRECTION && grid->directions != REN_MAX_DIRECTIONS) {
		fail("a sheet has 1 or 32 directions", OT_OK);
	}
	if (grid->frames < 1 || grid->frames > REN_MAX_FRAMES) {
		fail("a sheet has 1 to REN_MAX_FRAMES frames", OT_OK);
	}
	for (int32_t axis = 0; axis < REN_AXES; axis++) {
		if (!in_cell_range(grid->cell[axis], 1) || !in_cell_range(grid->anchor[axis], -REN_MAX_CELL_SIDE)) {
			fail("the cell and the anchor are in range", OT_OK);
		}
	}
	if (grid->point_count < 0 || grid->point_count > REN_MAX_POINTS) {
		fail("a sheet has 0 to REN_MAX_POINTS points", OT_OK);
	}
	for (int32_t i = 0; i < grid->point_count; i++) {
		if (!is_name_in(grid->point[i].name, data, size) || grid->point[i].kind > REN_POINT_SMOKE) {
			fail("a point has a name from the input and a known kind", OT_OK);
		}
	}
}

static bool in_range(int32_t value, int32_t count)
{
	return (bool)(value >= 0 && value < count);
}

static bool ends_at_none(const ren_manifest *manifest, int32_t layer)
{
	for (int32_t step = 0; in_range(layer, manifest->layer_count) && step < manifest->layer_count; step++) {
		layer = manifest->layer[layer].parent;
	}
	return (bool)(layer == REN_NO_PARENT);
}

static void check_manifest(const ren_manifest *manifest)
{
	if (manifest->variant_count < 1 || manifest->layer_count < 1 || manifest->sheet_count < manifest->variant_count) {
		fail("an item has a variant, a layer, and a sheet for each variant", OT_OK);
	}
	for (int32_t i = 0; i < manifest->layer_count; i++) {
		if (!ends_at_none(manifest, i)) {
			fail("following the parents from any layer ends at none", OT_OK);
		}
	}
	for (int32_t i = 0; i < manifest->animation_count; i++) {
		if (manifest->animation[i].frames < 1 || manifest->animation[i].frames > REN_MAX_FRAMES) {
			fail("an animation has 1 to REN_MAX_FRAMES frames", OT_OK);
		}
	}
	for (int32_t i = 0; i < manifest->sheet_count; i++) {
		const ren_sheet_key key = manifest->sheet[i];
		if (!in_range(key.variant, manifest->variant_count) || !in_range(key.layer, manifest->layer_count) ||
			!in_range(key.animation, manifest->animation_count)) {
			fail("a sheet names a variant, a layer, and an animation of the item", OT_OK);
		}
	}
}

static void check_error(ot_err err, int32_t line, const uint8_t *data, size_t size, bool untouched)
{
	const char *name = ot_err_str(err);
	if (!starts_with(name, k_table_errors) && !starts_with(name, k_sheet_errors)) {
		fail("the parsers return only table and sheet errors", err);
	}
	if (line < 1 || line > line_count(data, size)) {
		fail("an error names a line of the input", err);
	}
	if (!untouched) {
		fail("an error leaves the output untouched", err);
	}
}

static void fuzz_grid(const uint8_t *data, size_t size)
{
	static ren_grid grid;
	memset(&grid, UNTOUCHED_BYTE, sizeof grid);
	int32_t line = SENTINEL_LINE;
	const ot_err err = ren_grid_parse((const char *)data, (int32_t)size, &grid, &line);
	if (err != OT_OK) {
		check_error(err, line, data, size, is_untouched(&grid, sizeof grid));
		return;
	}
	if (line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_grid(&grid, data, size);
}

static void fuzz_manifest(const uint8_t *data, size_t size)
{
	static ren_manifest manifest;
	memset(&manifest, UNTOUCHED_BYTE, sizeof manifest);
	int32_t line = SENTINEL_LINE;
	const ot_err err = ren_manifest_parse((const char *)data, (int32_t)size, &manifest, &line);
	if (err != OT_OK) {
		check_error(err, line, data, size, is_untouched(&manifest, sizeof manifest));
		return;
	}
	if (line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_manifest(&manifest);
}

static void fuzz_png(const uint8_t *data, size_t size)
{
	int32_t colors = SENTINEL_LINE;
	const ot_err err = ren_png_palette_size(data, size, &colors);
	if (err != OT_OK && !starts_with(ot_err_str(err), k_png_errors)) {
		fail("the PNG reader returns only PNG errors", err);
	}
	if (err != OT_OK && colors != SENTINEL_LINE) {
		fail("an error leaves the color count untouched", err);
	}
	if (err == OT_OK && (colors < 1 || colors > MAX_PNG_COLORS)) {
		fail("a PNG palette has 1 to 256 colors", err);
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	fuzz_grid(data, size);
	fuzz_manifest(data, size);
	fuzz_png(data, size);
	return 0;
}
