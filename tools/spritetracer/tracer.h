#ifndef TRACER_H
#define TRACER_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

enum {
	TRACER_MAX_PARTS = 64,
	TRACER_MAX_MATERIALS = 32,
	TRACER_MAX_POINTS = 32,
	TRACER_FIRE_SHADE_MAX = 7,
	TRACER_AXES = 3,
	TRACER_AFFINE_COLUMNS = 4,
	TRACER_TRANSLATION = 3,
	TRACER_TRANSPARENT = 0,
	TRACER_FIRST_RAMP_COLOR = 1,
	TRACER_SHADES = 8,
	TRACER_MAX_COLORS = 256,
	TRACER_MAX_RAMPS = (TRACER_MAX_COLORS - TRACER_FIRST_RAMP_COLOR) / TRACER_SHADES,
	TRACER_MAX_FACTIONS = 8,
	TRACER_DIRECTIONS = 32,
	TRACER_SAMPLES_PER_SIDE = 4,
	TRACER_SAMPLES = TRACER_SAMPLES_PER_SIDE * TRACER_SAMPLES_PER_SIDE,
	TRACER_SHADOW_RAYS = 16,
	TRACER_BOX_CORNERS = 8,
	TRACER_MAX_CORNERS = TRACER_MAX_PARTS * TRACER_BOX_CORNERS,
	TRACER_MAX_FRAMES = 32,
	TRACER_MAX_CELL_SIDE = 512,
};

extern const char k_tracer_fire_ramp[];
/* Each tracer_point_kind's name in model and sheet files. */
extern const char *const k_tracer_point_kinds[];

typedef enum tracer_shape {
	TRACER_SHAPE_BOX,
	TRACER_SHAPE_CYLINDER,
	TRACER_SHAPE_ELLIPSOID,
	TRACER_SHAPE_WEDGE,
} tracer_shape;

typedef enum tracer_pattern {
	TRACER_PATTERN_SOLID,
	TRACER_PATTERN_CAMO,
} tracer_pattern;

typedef enum tracer_weathering {
	TRACER_WEATHERING_MUD,
	TRACER_WEATHERING_DUST,
	TRACER_WEATHERING_RUST,
	TRACER_WEATHERING_SCORCH,
	TRACER_WEATHERING_SOOT,
	TRACER_WEATHERING_COUNT,
} tracer_weathering;

/* Each weathering kind and the camo pattern draw noise from their own layer.
 * Layers are append-only: a new kind takes the next one, so no pattern moves. */
typedef enum tracer_noise_layer {
	TRACER_LAYER_MUD,
	TRACER_LAYER_DUST,
	TRACER_LAYER_RUST,
	TRACER_LAYER_SCORCH,
	TRACER_LAYER_CAMO,
	TRACER_LAYER_SOOT,
	TRACER_NOISE_LAYERS,
} tracer_noise_layer;

extern const tracer_noise_layer k_tracer_weathering_layer[TRACER_WEATHERING_COUNT];

typedef enum tracer_point_kind {
	TRACER_POINT_MOUNT,
	TRACER_POINT_MUZZLE,
	TRACER_POINT_FIRE,
	TRACER_POINT_SMOKE,
} tracer_point_kind;

typedef struct tracer_vec3 {
	double xyz[TRACER_AXES];
} tracer_vec3;

typedef struct tracer_affine {
	double rows[TRACER_AXES][TRACER_AFFINE_COLUMNS];
} tracer_affine;

/* A fire-ramp material glows in its one fire_shade and has no weathering or
 * pattern ramp. Any other material has weathering amounts from 0 to 1, a fire
 * shade of 0, and a pattern ramp exactly when its pattern is camo. */
typedef struct tracer_model {
	double ground;

	int32_t part_count;
	tracer_shape part_shape[TRACER_MAX_PARTS];
	tracer_vec3 part_half_size[TRACER_MAX_PARTS];
	tracer_affine part_to_model[TRACER_MAX_PARTS];
	tracer_affine part_from_model[TRACER_MAX_PARTS];
	int32_t part_material[TRACER_MAX_PARTS];

	int32_t material_count;
	core_str material_ramp[TRACER_MAX_MATERIALS];
	tracer_pattern material_pattern[TRACER_MAX_MATERIALS];
	core_str material_pattern_ramp[TRACER_MAX_MATERIALS];
	uint32_t material_seed[TRACER_MAX_MATERIALS];
	double material_weathering[TRACER_MAX_MATERIALS][TRACER_WEATHERING_COUNT];
	int32_t material_fire_shade[TRACER_MAX_MATERIALS];

	int32_t point_count;
	core_str point_name[TRACER_MAX_POINTS];
	tracer_point_kind point_kind[TRACER_MAX_POINTS];
	tracer_vec3 point_at[TRACER_MAX_POINTS];
} tracer_model;

/* The master palette, as 0xRRGGBB colors. color[TRACER_TRANSPARENT] is 000000,
 * and shade s of ramp r is color[TRACER_FIRST_RAMP_COLOR + TRACER_SHADES × r + s],
 * with the ramps in file order and each one's shades from dark to light, so
 * color_count is TRACER_FIRST_RAMP_COLOR + TRACER_SHADES × ramp_count. Every
 * color is unique. */
typedef struct tracer_palette {
	int32_t ramp_count;
	core_str ramp_name[TRACER_MAX_RAMPS];
	int32_t color_count;
	uint32_t color[TRACER_MAX_COLORS];
} tracer_palette;

typedef struct tracer_ray {
	tracer_vec3 origin;
	tracer_vec3 dir;
} tracer_ray;

typedef struct tracer_hit {
	double t;
	tracer_vec3 normal;
} tracer_hit;

/* Direction d turns the model d × 11.25° clockwise from map north, seen from
 * above (docs/asset-formats.md). */
typedef struct tracer_turn {
	double cosine;
	double sine;
} tracer_turn;

/* Pixels from the projected model origin, with +y down. */
typedef struct tracer_vec2 {
	double x;
	double y;
} tracer_vec2;

/* A model-space point p projects to (right · p, down · p). view is the unit
 * direction into the screen. */
typedef struct tracer_camera {
	tracer_turn turn;
	tracer_vec3 right;
	tracer_vec3 down;
	tracer_vec3 view;
} tracer_camera;

typedef struct tracer_screen_box {
	tracer_vec2 min;
	tracer_vec2 max;
} tracer_screen_box;

typedef struct tracer_pixel_offset {
	int64_t x;
	int64_t y;
} tracer_pixel_offset;

/* Ramps as indices into the palette's ramps: each material's ramp, the ramp
 * of its camo's second color, which is its own ramp when its pattern is
 * solid, and the ramps that weathering paints with. */
typedef struct tracer_ramps {
	int32_t material[TRACER_MAX_MATERIALS];
	int32_t pattern[TRACER_MAX_MATERIALS];
	int32_t mud;
	int32_t rust;
	int32_t grey;
} tracer_ramps;

/* A point on a part's surface in model space, and the surface's outward unit
 * normal there. */
typedef struct tracer_surface {
	int32_t part;
	tracer_vec3 point;
	tracer_vec3 normal;
} tracer_surface;

/* A ramp, and a level from 0, its darkest shade, to TRACER_SHADES - 1, its
 * lightest, that rounds to the nearest shade. */
typedef struct tracer_paint {
	int32_t ramp;
	double level;
} tracer_paint;

/* width × height pixels in rows stride pixels apart, whose anchor pixel has
 * the model origin on its top-left corner. color receives palette indices,
 * and shadow receives TRACER_TRANSPARENT or the darkest shade of the grey
 * ramp, which is index 1 in the master palette. */
typedef struct tracer_cell {
	int32_t width;
	int32_t height;
	int32_t stride;
	int32_t anchor_x;
	int32_t anchor_y;
	uint8_t *color;
	uint8_t *shadow;
} tracer_cell;

/* A sprite sheet's grid (docs/asset-formats.md): TRACER_DIRECTIONS columns and
 * frame_count rows of cells, each cell_width × cell_height pixels, with the
 * model origin on the top-left corner of the anchor pixel in every cell. */
typedef struct tracer_sheet {
	int32_t frame_count;
	int32_t cell_width;
	int32_t cell_height;
	int32_t anchor_x;
	int32_t anchor_y;
} tracer_sheet;

/* Reads a model file (docs/asset-formats.md). Names are views into text, so
 * text must outlive out. On failure, out is untouched and *error_line is the
 * 1-based line at fault, or 1 when the file lacks its [model] section or a
 * part. On success, *error_line is untouched. */
OT_MUST_USE ot_err tracer_model_load(const char *text, int32_t len, tracer_model *out, int32_t *error_line);

/* Reads the palette file (docs/asset-formats.md). Ramp names are views into
 * text, so text must outlive out. On failure, out is untouched and *error_line
 * is the 1-based line at fault, or 1 when the file lacks its [palette] section
 * or a faction ramp. On success, *error_line is untouched. */
OT_MUST_USE ot_err tracer_palette_load(const char *text, int32_t len, tracer_palette *out, int32_t *error_line);

/* OT_ERR_PALETTE_NO_WEATHERING_RAMP when the palette lacks the mud, rust, or
 * grey ramp, with *unknown_ramp set to that name. Otherwise
 * OT_ERR_MODEL_UNKNOWN_RAMP when a material's ramp or pattern ramp is not a
 * ramp of the palette, with *unknown_ramp set to that name, a view into the
 * model's text. On failure, out is untouched. On success, *unknown_ramp is
 * untouched. */
OT_MUST_USE ot_err tracer_ramps_init(
	const tracer_model *model, const tracer_palette *palette, tracer_ramps *out, core_str *unknown_ramp);

/* Writes pixels, width × height palette indices row by row, to path as an
 * 8-bit indexed PNG whose PLTE is the master palette, whose tRNS makes index
 * 0 transparent and every other index opaque, and which has no color space
 * chunk (docs/asset-formats.md). Every index is below palette->color_count.
 * On OT_ERR_PNG_SAVE, SDL_GetError() says why, and path may hold part of a
 * file. */
OT_MUST_USE ot_err tracer_png_save(
	const char *path, const tracer_palette *palette, int32_t width, int32_t height, const uint8_t *pixels);

/* The corners of every part's bounding box in model space, TRACER_BOX_CORNERS
 * a part, so the model lies inside their convex hull. Returns their count. */
int32_t tracer_model_corners(const tracer_model *model, tracer_vec3 out[TRACER_MAX_CORNERS]);

/* A box that holds the center of every ground pixel that tracer_render shadows
 * for the model in the camera's direction. */
tracer_screen_box tracer_shadow_bounds(const tracer_model *model, const tracer_camera *camera);

/* The first crossing of the part's surface at a t above 0, the point
 * ray->origin + t × ray->dir, with the surface's outward unit normal in model
 * space. Every shape is closed, so a ray that touches an edge or a curved
 * surface hits it. Writes out only on a hit. ray->dir has a length squared
 * above 0. */
bool tracer_part_hit(const tracer_model *model, int32_t part, const tracer_ray *ray, tracer_hit *out);

/* The correctly rounded cosine and sine of every direction, the same bits on
 * every platform. */
void tracer_turns_init(tracer_turn out[TRACER_DIRECTIONS]);

/* The orthographic camera of every direction, 30° above the ground
 * (docs/art-direction.md), with the turns of tracer_turns_init. */
void tracer_cameras_init(tracer_camera out[TRACER_DIRECTIONS]);

tracer_vec2 tracer_project(const tracer_camera *camera, tracer_vec3 point);

/* The point that projects to screen, depth meters along view from the plane
 * through the model origin. */
tracer_vec3 tracer_unproject(const tracer_camera *camera, tracer_vec2 screen, double depth);

/* The ray through sample 0 to TRACER_SAMPLES - 1 of the pixel x columns right
 * of and y rows below the anchor pixel, whose top-left corner is the model
 * origin. The samples are the centers of a 4 × 4 grid over the pixel, row by
 * row. The ray starts start_depth meters along view from the plane through the
 * model origin. */
tracer_ray tracer_sample_ray(const tracer_camera *camera, double start_depth, int32_t x, int32_t y, int32_t sample);

/* The smallest box that holds every point's projection in every direction.
 * count is above 0. */
tracer_screen_box tracer_bounds(
	const tracer_camera cameras[TRACER_DIRECTIONS], const tracer_vec3 *points, int32_t count);

/* The point's projection in whole pixels, each axis rounded half away from
 * zero. The point is within the model loader's range. */
tracer_pixel_offset tracer_point_offset(const tracer_camera *camera, tracer_vec3 point);

/* The paint of a surface whose material isn't on the fire ramp, under light
 * from 0 to 1, the square root of the direct light (docs/asset-formats.md).
 * The level is the light's share of the ramp. Camo picks the material's ramp or its pattern ramp from value noise
 * of the seed in part space, so the pattern moves with its part. Weathering
 * covers it, each kind where its own noise falls below its amount: soot, in
 * dark grey shades that follow the direct light; then scorch, darker in grey as the
 * amount grows; then mud, fading out 1.2 m above the
 * ground; then dust in the light half of mud, as much as the surface faces
 * up; then rust in streaks that run down the model. ramps are the model's. */
tracer_paint tracer_paint_at(
	const tracer_model *model, const tracer_ramps *ramps, const tracer_surface *at, double light);

/* Renders the model as the camera sees it, lit by the sun and the sky
 * (docs/art-direction.md). A pixel is opaque when at least half of its
 * samples hit the model. It shows the hit sample nearest its center, the
 * first in row order on a tie, in its material's paint, as the shade nearest
 * the square root of its direct light. A fire-ramp material shows its one
 * shade. A shadow pixel is on when at least half of the shadow rays from the
 * ground at its center are blocked. Then tracer_outline inks the silhouette in
 * the darkest grey shade, with every fire-ramp color glowing. ramps are the
 * model's, and every buffer pixel of the cell is in bounds. */
void tracer_render(
	const tracer_model *model, const tracer_ramps *ramps, const tracer_camera *camera, const tracer_cell *cell);

/* Turns to ink each opaque color pixel with a transparent 4-neighbour, where
 * pixels outside the cell count as transparent, unless glowing[color] or the
 * pixel keeps its light. A pixel keeps its light when, along rows or along
 * columns, the pixel before it is transparent and the part is at most 2 px
 * thick from it: the near side of a thin part stays lit, and a 1-px part is
 * never ink. Only colors change, never opacity, so the order of visits does
 * not matter. */
void tracer_outline(const tracer_cell *cell, uint8_t ink, const bool glowing[TRACER_MAX_COLORS]);

/* The grid of a sheet of frame_count frames, from 1 to TRACER_MAX_FRAMES, in
 * frame order. Its cell holds the model origin and every pixel that
 * tracer_render paints, color or ground shadow, for any frame in any
 * direction. It is sized from the corners of each part's bounding box and the
 * ground shadows of every shadow ray, so it may have a few pixels to spare.
 * OT_ERR_SHEET_GROUND when a frame's ground differs from the first
 * frame's, and OT_ERR_SHEET_POINTS when its point names and kinds do, with
 * *bad_frame set to that frame. OT_ERR_SHEET_TOO_LARGE when the cell would be
 * wider or taller than TRACER_MAX_CELL_SIDE pixels. On failure, out is
 * untouched. */
OT_MUST_USE ot_err tracer_sheet_layout(
	const tracer_model *frames, int32_t frame_count, tracer_sheet *out, int32_t *bad_frame);

/* Renders frame f in direction d into column d and row f of the color and
 * shadow sheets, each TRACER_DIRECTIONS × cell_width pixels wide and
 * frame_count × cell_height pixels tall, row by row. ramps[f] are frame f's. */
void tracer_sheet_render(
	const tracer_sheet *sheet, const tracer_model *frames, const tracer_ramps *ramps, uint8_t *color, uint8_t *shadow);

/* Writes the sheet's metadata file to path (docs/asset-formats.md), with the
 * offsets of first_frame's points. On OT_ERR_SHEET_SAVE, SDL_GetError() says
 * why, and path may hold part of a file. */
OT_MUST_USE ot_err tracer_sheet_save(const char *path, const tracer_sheet *sheet, const tracer_model *first_frame);

#endif
