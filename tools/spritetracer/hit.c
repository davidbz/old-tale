#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "spritetracer/tracer.h"

enum {
	AXIS_X,
	AXIS_Y,
	AXIS_Z,
};

enum {
	CROSS_SECTION_AXES = 2,
};

typedef struct span {
	double enter;
	double exit;
	tracer_vec3 enter_normal;
	tracer_vec3 exit_normal;
} span;

typedef bool (*shape_clip)(span *s, const tracer_ray *ray, const tracer_vec3 *half);

static double dot(tracer_vec3 a, tracer_vec3 b)
{
	double sum = 0.0;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		sum += a.xyz[i] * b.xyz[i];
	}
	return sum;
}

static tracer_vec3 rotate(const tracer_affine *transform, tracer_vec3 v)
{
	tracer_vec3 out = { { 0.0 } };
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		for (int32_t col = 0; col < TRACER_AXES; col++) {
			out.xyz[row] += transform->rows[row][col] * v.xyz[col];
		}
	}
	return out;
}

static tracer_vec3 place(const tracer_affine *transform, tracer_vec3 point)
{
	tracer_vec3 out = rotate(transform, point);
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		out.xyz[row] += transform->rows[row][TRACER_TRANSLATION];
	}
	return out;
}

static tracer_vec3 normal_to_model(const tracer_affine *from_model, tracer_vec3 local)
{
	tracer_vec3 normal = { { 0.0 } };
	for (int32_t col = 0; col < TRACER_AXES; col++) {
		for (int32_t row = 0; row < TRACER_AXES; row++) {
			normal.xyz[col] += from_model->rows[row][col] * local.xyz[row];
		}
	}
	const double length = sqrt(dot(normal, normal));
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		normal.xyz[i] /= length;
	}
	return normal;
}

static void clip(span *s, double t, bool entering, tracer_vec3 normal)
{
	if (entering) {
		if (t > s->enter) {
			s->enter = t;
			s->enter_normal = normal;
		}
		return;
	}
	if (t < s->exit) {
		s->exit = t;
		s->exit_normal = normal;
	}
}

static tracer_vec3 axis_normal(int32_t axis, double sign)
{
	tracer_vec3 normal = { { 0.0 } };
	normal.xyz[axis] = sign;
	return normal;
}

static bool clip_slab(span *s, const tracer_ray *ray, int32_t axis, double half)
{
	const double origin = ray->origin.xyz[axis];
	const double dir = ray->dir.xyz[axis];
	if (dir == 0.0) {
		return (bool)(origin >= -half && origin <= half);
	}
	clip(s, (-half - origin) / dir, (bool)(dir > 0.0), axis_normal(axis, -1.0));
	clip(s, (half - origin) / dir, (bool)(dir < 0.0), axis_normal(axis, 1.0));
	return true;
}

static bool clip_plane(span *s, const tracer_ray *ray, tracer_vec3 outward)
{
	const double start = dot(outward, ray->origin);
	const double speed = dot(outward, ray->dir);
	if (speed == 0.0) {
		return (bool)(start <= 0.0);
	}
	clip(s, -start / speed, (bool)(speed < 0.0), outward);
	return true;
}

static tracer_vec3 scale_down(tracer_vec3 v, const tracer_vec3 *half, int32_t axes)
{
	tracer_vec3 out = { { 0.0 } };
	for (int32_t i = 0; i < axes; i++) {
		out.xyz[i] = v.xyz[i] / half->xyz[i];
	}
	return out;
}

static tracer_vec3 step(tracer_vec3 from, double t, tracer_vec3 dir)
{
	tracer_vec3 out;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		out.xyz[i] = from.xyz[i] + (t * dir.xyz[i]);
	}
	return out;
}

/* In the space where the quadric is a unit sphere or cylinder, b² - ac
 * cancels when the ray starts far from a small part. Measuring from the
 * closest point instead keeps the root, and the normal, exact enough there. */
static bool clip_quadric(span *s, const tracer_ray *ray, const tracer_vec3 *half, int32_t axes)
{
	const tracer_vec3 origin = scale_down(ray->origin, half, axes);
	const tracer_vec3 dir = scale_down(ray->dir, half, axes);
	const double a = dot(dir, dir);
	if (a == 0.0) {
		return (bool)(dot(origin, origin) <= 1.0);
	}
	const double b = dot(origin, dir);
	const tracer_vec3 closest = step(origin, -b / a, dir);
	const double discriminant = a * (1.0 - dot(closest, closest));
	if (discriminant < 0.0) {
		return false;
	}
	const double root = sqrt(discriminant);
	const tracer_vec3 entry_point = step(closest, -root / a, dir);
	const tracer_vec3 exit_point = step(closest, root / a, dir);
	clip(s, (-b - root) / a, true, scale_down(entry_point, half, axes));
	clip(s, (-b + root) / a, false, scale_down(exit_point, half, axes));
	return true;
}

static bool clip_box(span *s, const tracer_ray *ray, const tracer_vec3 *half)
{
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		if (!clip_slab(s, ray, axis, half->xyz[axis])) {
			return false;
		}
	}
	return true;
}

static bool clip_cylinder(span *s, const tracer_ray *ray, const tracer_vec3 *half)
{
	return (bool)(clip_quadric(s, ray, half, CROSS_SECTION_AXES) && clip_slab(s, ray, AXIS_Z, half->xyz[AXIS_Z]));
}

static bool clip_ellipsoid(span *s, const tracer_ray *ray, const tracer_vec3 *half)
{
	return clip_quadric(s, ray, half, TRACER_AXES);
}

static bool clip_wedge(span *s, const tracer_ray *ray, const tracer_vec3 *half)
{
	const tracer_vec3 slope = { { half->xyz[AXIS_Z], 0.0, half->xyz[AXIS_X] } };
	return (bool)(clip_box(s, ray, half) && clip_plane(s, ray, slope));
}

static const shape_clip k_clips[] = {
	[TRACER_SHAPE_BOX] = clip_box,
	[TRACER_SHAPE_CYLINDER] = clip_cylinder,
	[TRACER_SHAPE_ELLIPSOID] = clip_ellipsoid,
	[TRACER_SHAPE_WEDGE] = clip_wedge,
};

bool tracer_part_hit(const tracer_model *model, int32_t part, const tracer_ray *ray, tracer_hit *out)
{
	assert(part >= 0 && part < model->part_count);
	assert(dot(ray->dir, ray->dir) > 0.0);
	const tracer_affine *from_model = &model->part_from_model[part];
	const tracer_ray local = { .origin = place(from_model, ray->origin), .dir = rotate(from_model, ray->dir) };
	span s = { .enter = -DBL_MAX, .exit = DBL_MAX };
	const bool crosses = k_clips[model->part_shape[part]](&s, &local, &model->part_half_size[part]);
	if (!crosses || s.enter > s.exit || s.exit <= 0.0) {
		return false;
	}
	const bool starts_inside = (bool)(s.enter <= 0.0);
	out->t = starts_inside ? s.exit : s.enter;
	out->normal = normal_to_model(from_model, starts_inside ? s.exit_normal : s.enter_normal);
	return true;
}

static tracer_vec3 box_corner(const tracer_vec3 *half, uint32_t corner)
{
	tracer_vec3 out;
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		const bool high = (bool)(((corner >> (uint32_t)axis) & 1U) != 0U);
		out.xyz[axis] = high ? half->xyz[axis] : -half->xyz[axis];
	}
	return out;
}

int32_t tracer_model_corners(const tracer_model *model, tracer_vec3 out[TRACER_MAX_CORNERS])
{
	int32_t count = 0;
	for (int32_t p = 0; p < model->part_count; p++) {
		for (uint32_t corner = 0; corner < TRACER_BOX_CORNERS; corner++) {
			out[count] = place(&model->part_to_model[p], box_corner(&model->part_half_size[p], corner));
			count++;
		}
	}
	return count;
}
