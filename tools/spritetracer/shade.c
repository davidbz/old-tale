#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/str.h"
#include "spritetracer/tracer.h"

enum {
	AXIS_X,
	AXIS_Y,
	AXIS_Z,
};

enum {
	SHADE_STEPS = TRACER_SHADES - 1,
	OPAQUE_SAMPLES = TRACER_SAMPLES / 2,
	LAST_SAMPLE_INDEX = TRACER_SAMPLES_PER_SIDE - 1,
	PIXEL_AXES = 2,
	MORE_RIMS_THAN_ANY_SAMPLE = PIXEL_AXES + 1,
	NO_PART = -1,
};

static const double k_cos_50 = 0x1.491b7523c161dp-1;
static const double k_sin_50 = 0x1.8836fa2cf5039p-1;
static const double k_sun_share = 0.35;
static const double k_sky_share = 0.65;
static const double k_half = 0.5;
static const double k_shade_steps = SHADE_STEPS;

typedef struct surface {
	int32_t part;
	tracer_vec3 point;
	tracer_vec3 normal;
} surface;

typedef struct scene {
	const tracer_model *model;
	const tracer_ramps *ramps;
	const tracer_camera *camera;
	tracer_vec3 sun;
} scene;

static double dot(tracer_vec3 a, tracer_vec3 b)
{
	double sum = 0.0;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		sum += a.xyz[i] * b.xyz[i];
	}
	return sum;
}

static tracer_vec3 combine(double a, tracer_vec3 u, double b, tracer_vec3 v)
{
	tracer_vec3 out;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		out.xyz[i] = (a * u.xyz[i]) + (b * v.xyz[i]);
	}
	return out;
}

static tracer_vec3 sun_for(tracer_turn turn)
{
	const tracer_vec3 west = { { -turn.sine, turn.cosine, 0.0 } };
	const tracer_vec3 up = { { 0.0, 0.0, 1.0 } };
	return combine(k_cos_50, west, k_sin_50, up);
}

static double light_at(const scene *s, const surface *at)
{
	const double sky = k_sky_share * (1.0 + at->normal.xyz[AXIS_Z]) * k_half;
	const double facing = dot(at->normal, s->sun);
	if (facing <= 0.0) {
		return sky;
	}
	return sky + (k_sun_share * facing);
}

static bool first_hit(const tracer_model *model, const tracer_ray *ray, surface *out)
{
	tracer_hit nearest = { .t = DBL_MAX };
	int32_t nearest_part = NO_PART;
	for (int32_t p = 0; p < model->part_count; p++) {
		tracer_hit hit;
		if (tracer_part_hit(model, p, ray, &hit) && hit.t < nearest.t) {
			nearest = hit;
			nearest_part = p;
		}
	}
	if (nearest_part == NO_PART) {
		return false;
	}
	*out = (surface){
		.part = nearest_part,
		.point = combine(1.0, ray->origin, nearest.t, ray->dir),
		.normal = nearest.normal,
	};
	return true;
}

static bool on_rim(int32_t index)
{
	return (bool)(index == 0 || index == LAST_SAMPLE_INDEX);
}

static int32_t rims(int32_t sample)
{
	return (int32_t)on_rim(sample % TRACER_SAMPLES_PER_SIDE) + (int32_t)on_rim(sample / TRACER_SAMPLES_PER_SIDE);
}

static bool pixel_surface(const scene *s, int32_t x, int32_t y, surface *out)
{
	int32_t hits = 0;
	int32_t nearest_rims = MORE_RIMS_THAN_ANY_SAMPLE;
	for (int32_t sample = 0; sample < TRACER_SAMPLES; sample++) {
		const tracer_ray ray = tracer_sample_ray(s->camera, x, y, sample);
		surface hit;
		if (!first_hit(s->model, &ray, &hit)) {
			continue;
		}
		hits++;
		if (rims(sample) < nearest_rims) {
			nearest_rims = rims(sample);
			*out = hit;
		}
	}
	return (bool)(hits >= OPAQUE_SAMPLES);
}

static int32_t nearest_shade(double level)
{
	assert(level >= 0.0 && level <= k_shade_steps);
	return (int32_t)floor(level + k_half);
}

static uint8_t color_index(int32_t ramp, int32_t shade)
{
	return (uint8_t)(TRACER_FIRST_RAMP_COLOR + (TRACER_SHADES * ramp) + shade);
}

static uint8_t surface_color(const scene *s, const surface *at)
{
	const int32_t material = s->model->part_material[at->part];
	const int32_t ramp = s->ramps->material[material];
	if (core_str_eq(s->model->material_ramp[material], k_tracer_fire_ramp)) {
		return color_index(ramp, s->model->material_fire_shade[material]);
	}
	return color_index(ramp, nearest_shade(light_at(s, at) * k_shade_steps));
}

void tracer_render(
	const tracer_model *model, const tracer_ramps *ramps, const tracer_camera *camera, const tracer_cell *cell)
{
	assert(cell->width > 0 && cell->height > 0 && cell->width <= cell->stride && cell->color != NULL);
	const scene s = { .model = model, .ramps = ramps, .camera = camera, .sun = sun_for(camera->turn) };
	for (int32_t row = 0; row < cell->height; row++) {
		for (int32_t col = 0; col < cell->width; col++) {
			const int32_t x = col - cell->anchor_x;
			const int32_t y = row - cell->anchor_y;
			const int32_t at = (row * cell->stride) + col;
			surface hit;
			cell->color[at] = pixel_surface(&s, x, y, &hit) ? surface_color(&s, &hit) : TRACER_TRANSPARENT;
		}
	}
}
