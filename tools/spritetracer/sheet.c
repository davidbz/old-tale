#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "spritetracer/tracer.h"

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
	tracer_screen_box box = tracer_bounds(cameras, corners, count);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		box = joined(box, tracer_shadow_bounds(frame, &cameras[d]));
	}
	return box;
}

/* A pixel whose samples or center fall in the box lies between the floor of
 * its top-left corner and the ceiling of its bottom-right one. The box holds
 * the origin, so a cell within the limit keeps every value small. */
static OT_MUST_USE ot_err cell_around(tracer_screen_box box, int32_t frame_count, tracer_sheet *out)
{
	const double left = floor(box.min.x);
	const double top = floor(box.min.y);
	const double right = -floor(-box.max.x);
	const double bottom = -floor(-box.max.y);
	if (right - left > k_max_cell_side || bottom - top > k_max_cell_side) {
		return OT_ERR_SHEET_TOO_LARGE;
	}
	*out = (tracer_sheet){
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
	return cell_around(box, frame_count, out);
}
