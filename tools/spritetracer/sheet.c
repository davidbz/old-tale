#include <SDL3/SDL_iostream.h>

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "spritetracer/tracer.h"

enum {
	SHEET_VERSION = 1,
};

static const double k_max_cell_side = TRACER_MAX_CELL_SIDE;

static bool has_point(const tracer_model *model, core_str name, tracer_point_kind kind)
{
	for (int32_t i = 0; i < model->point_count; i++) {
		if (core_str_same(model->point_name[i], name)) {
			return (bool)(model->point_kind[i] == kind);
		}
	}
	return false;
}

/* Point names are unique in a model file, so equal counts and one-way
 * inclusion make the two sets equal. */
static bool same_points(const tracer_model *first, const tracer_model *frame)
{
	if (frame->point_count != first->point_count) {
		return false;
	}
	for (int32_t i = 0; i < frame->point_count; i++) {
		if (!has_point(first, frame->point_name[i], frame->point_kind[i])) {
			return false;
		}
	}
	return true;
}

static OT_MUST_USE ot_err check_frames(const tracer_model *frames, int32_t frame_count, int32_t *bad_frame)
{
	for (int32_t f = 1; f < frame_count; f++) {
		if (frames[f].ground != frames[0].ground) {
			*bad_frame = f;
			return OT_ERR_SHEET_GROUND;
		}
		if (frames[f].directions != frames[0].directions) {
			*bad_frame = f;
			return OT_ERR_SHEET_DIRECTIONS;
		}
		if (!same_points(&frames[0], &frames[f])) {
			*bad_frame = f;
			return OT_ERR_SHEET_POINTS;
		}
	}
	return OT_OK;
}

static tracer_screen_box joined(tracer_screen_box a, tracer_screen_box b)
{
	return (tracer_screen_box){
		.min = { .x = b.min.x < a.min.x ? b.min.x : a.min.x, .y = b.min.y < a.min.y ? b.min.y : a.min.y },
		.max = { .x = b.max.x > a.max.x ? b.max.x : a.max.x, .y = b.max.y > a.max.y ? b.max.y : a.max.y },
	};
}

static tracer_screen_box frame_bounds(const tracer_model *frame, const tracer_camera cameras[TRACER_DIRECTIONS])
{
	tracer_vec3 corners[TRACER_MAX_CORNERS];
	const int32_t count = tracer_model_corners(frame, corners);
	tracer_screen_box box = tracer_bounds(cameras, frame->directions, corners, count);
	for (int32_t d = 0; d < frame->directions; d++) {
		box = joined(box, tracer_shadow_bounds(frame, &cameras[d]));
	}
	return box;
}

/* A pixel whose samples or center fall in the box lies between the floor of
 * its top-left corner and the ceiling of its bottom-right one. The box holds
 * the origin, so a cell within the limit keeps every value small. */
static OT_MUST_USE ot_err cell_around(tracer_screen_box box, int32_t directions, int32_t frame_count, tracer_sheet *out)
{
	const double left = floor(box.min.x);
	const double top = floor(box.min.y);
	const double right = -floor(-box.max.x);
	const double bottom = -floor(-box.max.y);
	if (right - left > k_max_cell_side || bottom - top > k_max_cell_side) {
		return OT_ERR_SHEET_TOO_LARGE;
	}
	*out = (tracer_sheet){
		.directions = directions,
		.frame_count = frame_count,
		.cell_width = (int32_t)(right - left),
		.cell_height = (int32_t)(bottom - top),
		.anchor_x = (int32_t)-left,
		.anchor_y = (int32_t)-top,
	};
	return OT_OK;
}

ot_err tracer_sheet_layout(const tracer_model *frames, int32_t frame_count, tracer_sheet *out, int32_t *bad_frame)
{
	assert(frame_count > 0 && frame_count <= TRACER_MAX_FRAMES);
	const ot_err err = check_frames(frames, frame_count, bad_frame);
	if (err != OT_OK) {
		return err;
	}
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	tracer_screen_box box = { .min = { 0.0, 0.0 }, .max = { 0.0, 0.0 } };
	for (int32_t f = 0; f < frame_count; f++) {
		box = joined(box, frame_bounds(&frames[f], cameras));
	}
	return cell_around(box, frames[0].directions, frame_count, out);
}

void tracer_sheet_render(
	const tracer_sheet *sheet, const tracer_model *frames, const tracer_ramps *ramps, uint8_t *color, uint8_t *shadow)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	const int32_t stride = sheet->directions * sheet->cell_width;
	for (int32_t f = 0; f < sheet->frame_count; f++) {
		for (int32_t d = 0; d < sheet->directions; d++) {
			const ptrdiff_t corner = ((ptrdiff_t)f * sheet->cell_height * stride) + ((ptrdiff_t)d * sheet->cell_width);
			const tracer_cell cell = {
				.width = sheet->cell_width,
				.height = sheet->cell_height,
				.stride = stride,
				.anchor_x = sheet->anchor_x,
				.anchor_y = sheet->anchor_y,
				.color = color + corner,
				.shadow = shadow + corner,
			};
			tracer_render(&frames[f], &ramps[f], &cameras[d], &cell);
		}
	}
}

static bool print_header(SDL_IOStream *io, const tracer_sheet *sheet)
{
	const size_t printed =
		SDL_IOprintf(io, "[sheet]\nversion = %d\ndirections = %d\nframes = %d\ncell = %d %d\nanchor = %d %d\n",
			SHEET_VERSION, (int)sheet->directions, (int)sheet->frame_count, (int)sheet->cell_width,
			(int)sheet->cell_height, (int)sheet->anchor_x, (int)sheet->anchor_y);
	return printed > 0;
}

static bool print_point(SDL_IOStream *io, const tracer_sheet *sheet, const tracer_model *frame, int32_t point,
	const tracer_camera cameras[TRACER_DIRECTIONS])
{
	const core_str name = frame->point_name[point];
	const char *kind = k_tracer_point_kinds[frame->point_kind[point]];
	if (SDL_IOprintf(io, "\n[point %.*s]\nkind = %s\n", (int)name.len, name.ptr, kind) == 0) {
		return false;
	}
	for (int32_t d = 0; d < sheet->directions; d++) {
		const tracer_pixel_offset offset = tracer_point_offset(&cameras[d], frame->point_at[point]);
		if (SDL_IOprintf(io, "d%02d = %lld %lld\n", (int)d, (long long)offset.x, (long long)offset.y) == 0) {
			return false;
		}
	}
	return true;
}

ot_err tracer_sheet_save(const char *path, const tracer_sheet *sheet, const tracer_model *first_frame)
{
	SDL_IOStream *io = SDL_IOFromFile(path, "wb");
	if (io == NULL) {
		return OT_ERR_SHEET_SAVE;
	}
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	bool printed = print_header(io, sheet);
	for (int32_t p = 0; printed && p < first_frame->point_count; p++) {
		printed = print_point(io, sheet, first_frame, p, cameras);
	}
	const bool closed = SDL_CloseIO(io);
	return (printed && closed) ? OT_OK : OT_ERR_SHEET_SAVE;
}
