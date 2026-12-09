#ifndef REN_SHEET_H
#define REN_SHEET_H

#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

enum {
	REN_MAX_DIRECTIONS = 32,
	REN_MAX_FRAMES = 32,
	REN_MAX_POINTS = 32,
	REN_MAX_CELL_SIDE = 512,
	REN_AXES = 2,
};

typedef enum ren_point_kind {
	REN_POINT_MOUNT,
	REN_POINT_MUZZLE,
	REN_POINT_FIRE,
	REN_POINT_SMOKE,
} ren_point_kind;

/* offset[d] is the point's pixel offset from the anchor in direction d, x
 * then y, with +y down. */
typedef struct ren_point {
	core_str name;
	ren_point_kind kind;
	int16_t offset[REN_MAX_DIRECTIONS][REN_AXES];
} ren_point;

/* One sheet's grid, from its .sheet file (docs/asset-formats.md). Columns are
 * directions and rows are frames, so the image is directions × cell[0] pixels
 * wide and frames × cell[1] tall. */
typedef struct ren_grid {
	int32_t directions;
	int32_t frames;
	int32_t cell[REN_AXES];
	int32_t anchor[REN_AXES];
	int32_t point_count;
	ren_point point[REN_MAX_POINTS];
} ren_grid;

/* Point names are views into text, so text must outlive out. On failure, out is
 * untouched and *error_line is the 1-based line at fault, or 1 when the file
 * lacks its [sheet] section. On success, *error_line is untouched. */
OT_MUST_USE ot_err ren_grid_parse(const char *text, int32_t len, ren_grid *out, int32_t *error_line);

#endif
