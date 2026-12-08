#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "core/tbl.h"
#include "fuzz_target.h"

enum {
	SENTINEL_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	TRANSPARENT_RGB = 0x000000,
	COLOR_MAX = 0xffffff,
};

static const char k_table_errors[] = "OT_ERR_TBL_";
static const char k_palette_errors[] = "OT_ERR_PALETTE_";

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "palette_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool starts_with(const char *text, const char *prefix)
{
	return (bool)(strncmp(text, prefix, strlen(prefix)) == 0);
}

static bool is_name_in(core_str name, const uint8_t *data, size_t size)
{
	const uint8_t *start = (const uint8_t *)name.ptr;
	const bool inside = (bool)(name.len > 0 && start >= data && start + name.len <= data + size);
	return (bool)(inside && core_tbl_check_name(name) == OT_OK);
}

static void check_ramps(const core_palette *palette, const uint8_t *data, size_t size)
{
	if (palette->ramp_count < 1 || palette->ramp_count > CORE_PALETTE_MAX_RAMPS) {
		fail("a palette has from 1 to CORE_PALETTE_MAX_RAMPS ramps", OT_OK);
	}
	for (int32_t r = 0; r < palette->ramp_count; r++) {
		if (!is_name_in(palette->ramp_name[r], data, size)) {
			fail("a ramp's name is a name in the input", OT_OK);
		}
		for (int32_t other = 0; other < r; other++) {
			if (core_str_same(palette->ramp_name[r], palette->ramp_name[other])) {
				fail("every ramp has its own name", OT_OK);
			}
		}
	}
}

static void check_colors(const core_palette *palette)
{
	if (palette->color_count != CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * palette->ramp_count)) {
		fail("the master palette has 1 + 8 × ramps colors", OT_OK);
	}
	if (palette->color[CORE_PALETTE_TRANSPARENT] != TRANSPARENT_RGB) {
		fail("the transparent color is 000000", OT_OK);
	}
	for (int32_t i = CORE_PALETTE_FIRST_RAMP_COLOR; i < palette->color_count; i++) {
		if (palette->color[i] == TRANSPARENT_RGB || palette->color[i] > COLOR_MAX) {
			fail("a shade is a 24-bit color other than 000000", OT_OK);
		}
		for (int32_t other = CORE_PALETTE_FIRST_RAMP_COLOR; other < i; other++) {
			if (palette->color[i] == palette->color[other]) {
				fail("every color of the master palette is unique", OT_OK);
			}
		}
	}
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

static int32_t line_count(const uint8_t *data, size_t size)
{
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	return lines;
}

static void check_error(ot_err err, int32_t error_line, const uint8_t *data, size_t size)
{
	const char *name = ot_err_str(err);
	if (!starts_with(name, k_table_errors) && !starts_with(name, k_palette_errors)) {
		fail("the loader returns only table and palette errors", err);
	}
	if (error_line < 1 || error_line > line_count(data, size)) {
		fail("an error names a line of the input", err);
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	core_palette palette;
	memset(&palette, UNTOUCHED_BYTE, sizeof(palette));
	int32_t error_line = SENTINEL_LINE;
	const ot_err err = core_palette_load((const char *)data, (int32_t)size, &palette, &error_line);
	if (err != OT_OK) {
		check_error(err, error_line, data, size);
		if (!is_untouched(&palette, sizeof(palette))) {
			fail("an error leaves the palette untouched", err);
		}
		return 0;
	}
	if (error_line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_ramps(&palette, data, size);
	check_colors(&palette);
	return 0;
}
