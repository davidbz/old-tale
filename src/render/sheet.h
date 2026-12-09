#ifndef REN_SHEET_H
#define REN_SHEET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

enum {
	REN_MAX_DIRECTIONS = 32,
	REN_MAX_FRAMES = 32,
	REN_MAX_POINTS = 32,
	REN_MAX_CELL_SIDE = 512,
	REN_AXES = 2,
	REN_MAX_VARIANTS = 32,
	REN_MAX_LAYERS = 8,
	REN_MAX_ANIMATIONS = 16,
	REN_MAX_SHEETS = 64,
	REN_NO_PARENT = -1,
};

typedef enum ren_point_kind {
	REN_POINT_MOUNT,
	REN_POINT_MUZZLE,
	REN_POINT_FIRE,
	REN_POINT_SMOKE,
} ren_point_kind;

typedef struct ren_point {
	core_str name;
	ren_point_kind kind;
	int16_t offset[REN_MAX_DIRECTIONS][REN_AXES];
} ren_point;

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

/* A child layer draws its anchor on its parent's point named mount. */
typedef struct ren_layer {
	core_str name;
	int32_t parent;
	core_str mount;
} ren_layer;

typedef struct ren_animation {
	core_str name;
	bool loop;
	int32_t frames;
	int32_t frame_ms[REN_MAX_FRAMES];
} ren_animation;

/* The sheet ITEM.VARIANT.LAYER.ANIMATION, by index into the manifest. */
typedef struct ren_sheet_key {
	int32_t variant;
	int32_t layer;
	int32_t animation;
} ren_sheet_key;

/* An item manifest (docs/asset-formats.md). Variants are in display order and
 * layers and animations in file order. The sheets go by variant, then layer,
 * then the order the variant lists the layer's animations in. */
typedef struct ren_manifest {
	int32_t variant_count;
	core_str variant[REN_MAX_VARIANTS];
	int32_t layer_count;
	ren_layer layer[REN_MAX_LAYERS];
	int32_t animation_count;
	ren_animation animation[REN_MAX_ANIMATIONS];
	int32_t sheet_count;
	ren_sheet_key sheet[REN_MAX_SHEETS];
} ren_manifest;

/* As ren_grid_parse, for an ITEM.item file, with 1 for a file that lacks its
 * [item] section. */
OT_MUST_USE ot_err ren_manifest_parse(const char *text, int32_t len, ren_manifest *out, int32_t *error_line);

/* Walks a PNG file's chunks and checks the chunk rules of docs/asset-formats.md,
 * without decoding the pixels. *colors is the PLTE chunk's color count. */
OT_MUST_USE ot_err ren_png_check(const uint8_t *png, size_t size, int32_t *colors);

/* Checks the rules that join a manifest to its sheets, where grid[s] is the
 * grid of manifest->sheet[s]. On failure, *sheet is the sheet at fault. */
OT_MUST_USE ot_err ren_item_check(const ren_manifest *manifest, const ren_grid *grid, int32_t *sheet);

#endif
