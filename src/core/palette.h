#ifndef CORE_PALETTE_H
#define CORE_PALETTE_H

#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

enum {
	CORE_PALETTE_TRANSPARENT = 0,
	CORE_PALETTE_FIRST_RAMP_COLOR = 1,
	CORE_PALETTE_SHADES = 8,
	CORE_PALETTE_MAX_COLORS = 256,
	CORE_PALETTE_MAX_RAMPS = (CORE_PALETTE_MAX_COLORS - CORE_PALETTE_FIRST_RAMP_COLOR) / CORE_PALETTE_SHADES,
	CORE_PALETTE_MAX_FACTIONS = 8,
};

/* The master palette, as 0xRRGGBB colors. color[CORE_PALETTE_TRANSPARENT] is
 * 000000, and shade s of ramp r is
 * color[CORE_PALETTE_FIRST_RAMP_COLOR + CORE_PALETTE_SHADES × r + s], with the
 * ramps in file order and each one's shades from dark to light, so color_count
 * is CORE_PALETTE_FIRST_RAMP_COLOR + CORE_PALETTE_SHADES × ramp_count. Every
 * color is unique. The ramp faction_ramp holds the shades of the faction its
 * file names, and a sprite repaints in faction f by taking faction_shade[f]
 * for that ramp's shades instead, in file order. */
typedef struct core_palette {
	int32_t ramp_count;
	core_str ramp_name[CORE_PALETTE_MAX_RAMPS];
	int32_t color_count;
	uint32_t color[CORE_PALETTE_MAX_COLORS];
	int32_t faction_ramp;
	int32_t faction_count;
	core_str faction_name[CORE_PALETTE_MAX_FACTIONS];
	uint32_t faction_shade[CORE_PALETTE_MAX_FACTIONS][CORE_PALETTE_SHADES];
} core_palette;

/* Reads the palette file (docs/asset-formats.md). Ramp names are views into
 * text, so text must outlive out. On failure, out is untouched and *error_line
 * is the 1-based line at fault, or 1 when the file lacks its [palette] section
 * or a faction ramp. On success, *error_line is untouched. */
OT_MUST_USE ot_err core_palette_load(const char *text, int32_t len, core_palette *out, int32_t *error_line);

#endif
