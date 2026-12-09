#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/palette.h"
#include "core/str.h"
#include "spritetracer/tracer.h"

enum {
	AXIS_X,
	AXIS_Y,
	AXIS_Z,
};

enum {
	RINGS = 2,
	SPOKE_STEP = TRACER_DIRECTIONS / TRACER_SHADOW_RAYS,
	SHADE_STEPS = CORE_PALETTE_SHADES - 1,
	OPAQUE_SAMPLES = TRACER_SAMPLES / 2,
	SHADOWING_RAYS = TRACER_SHADOW_RAYS / 2,
	LAST_SAMPLE_INDEX = TRACER_SAMPLES_PER_SIDE - 1,
	PIXEL_AXES = 2,
	MORE_RIMS_THAN_ANY_SAMPLE = PIXEL_AXES + 1,
	NO_PART = -1,
	DARKEST_SHADE = 0,
	THIN_PART_PIXELS = 2,
	NEAR_NEIGHBOUR = -1,
};

_Static_assert((TRACER_SHADOW_RAYS * SPOKE_STEP) == TRACER_DIRECTIONS, "the shadow rays take every other turn");

static const double k_cos_50 = 0x1.491b7523c161dp-1;
static const double k_sin_50 = 0x1.8836fa2cf5039p-1;
static const double k_tan_5 = 0x1.665a8349d55e1p-4;
static const double k_sun_share = 0.35;
static const double k_sky_share = 0.65;
static const double k_half = 0.5;
static const double k_three_quarters = 0.75;
static const double k_shadow_lift_m = 1e-4;
/* A hit counts only at t above 0, so rays start before the nearest corner. */
static const double k_ray_lead_m = 1.0;
static const double k_shadow_rays = TRACER_SHADOW_RAYS;
static const double k_shade_steps = SHADE_STEPS;

typedef struct pixel_step {
	int32_t rows;
	int32_t cols;
} pixel_step;

static const pixel_step k_near_sides[] = { { .rows = 1, .cols = 0 }, { .rows = 0, .cols = 1 } };

typedef struct light {
	tracer_vec3 sun;
	tracer_vec3 ray[TRACER_SHADOW_RAYS];
} light;

typedef struct scene {
	const tracer_model *model;
	const tracer_ramps *ramps;
	const tracer_camera *camera;
	double ray_start;
	light light;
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

/* The shadow rays aim at points 22.5° apart around the sun's center,
 * alternately at 1/2 and √3/2 of its radius: the radii that halve the areas
 * of the disc's inner and outer halves. */
static light light_for(tracer_turn turn)
{
	const tracer_vec3 north = { { turn.cosine, turn.sine, 0.0 } };
	const tracer_vec3 west = { { -turn.sine, turn.cosine, 0.0 } };
	const tracer_vec3 up = { { 0.0, 0.0, 1.0 } };
	const tracer_vec3 above_sun = combine(-k_sin_50, west, k_cos_50, up);
	const double radii[RINGS] = { k_half * k_tan_5, sqrt(k_three_quarters) * k_tan_5 };
	tracer_turn spokes[TRACER_DIRECTIONS];
	tracer_turns_init(spokes);
	light out = { .sun = combine(k_cos_50, west, k_sin_50, up) };
	for (int32_t i = 0; i < TRACER_SHADOW_RAYS; i++) {
		const int32_t spoke_turn = i * SPOKE_STEP;
		const tracer_turn spoke = spokes[spoke_turn];
		const double radius = radii[i % RINGS];
		const tracer_vec3 across = combine(radius * spoke.cosine, north, radius * spoke.sine, above_sun);
		out.ray[i] = combine(1.0, out.sun, 1.0, across);
	}
	return out;
}

static bool blocked(const tracer_model *model, const tracer_ray *ray)
{
	tracer_hit hit;
	for (int32_t p = 0; p < model->part_count; p++) {
		if (tracer_part_hit(model, p, ray, &hit)) {
			return true;
		}
	}
	return false;
}

static int32_t rays_blocked(const scene *s, tracer_vec3 point, tracer_vec3 normal)
{
	const tracer_vec3 lifted = combine(1.0, point, k_shadow_lift_m, normal);
	int32_t count = 0;
	for (int32_t i = 0; i < TRACER_SHADOW_RAYS; i++) {
		const tracer_ray ray = { .origin = lifted, .dir = s->light.ray[i] };
		count += blocked(s->model, &ray) ? 1 : 0;
	}
	return count;
}

static double direct_light_at(const scene *s, const tracer_surface *at)
{
	const double sky = k_sky_share * (1.0 + at->normal.xyz[AXIS_Z]) * k_half;
	const double facing = dot(at->normal, s->light.sun);
	if (facing <= 0.0) {
		return sky;
	}
	const double reached = (double)(TRACER_SHADOW_RAYS - rays_blocked(s, at->point, at->normal)) / k_shadow_rays;
	return sky + (k_sun_share * facing * reached);
}

static double light_at(const scene *s, const tracer_surface *at)
{
	return sqrt(direct_light_at(s, at)) * s->model->light_scale;
}

static bool first_hit(const tracer_model *model, const tracer_ray *ray, tracer_surface *out)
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
	*out = (tracer_surface){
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

static bool pixel_surface(const scene *s, int32_t x, int32_t y, tracer_surface *out)
{
	int32_t hits = 0;
	int32_t nearest_rims = MORE_RIMS_THAN_ANY_SAMPLE;
	for (int32_t sample = 0; sample < TRACER_SAMPLES; sample++) {
		const tracer_ray ray = tracer_sample_ray(s->camera, s->ray_start, x, y, sample);
		tracer_surface hit;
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
	return (uint8_t)(CORE_PALETTE_FIRST_RAMP_COLOR + (CORE_PALETTE_SHADES * ramp) + shade);
}

static uint8_t surface_color(const scene *s, const tracer_surface *at)
{
	const int32_t material = s->model->part_material[at->part];
	if (core_str_eq(s->model->material_ramp[material], k_tracer_fire_ramp)) {
		return color_index(s->ramps->material[material], s->model->material_fire_shade[material]);
	}
	const tracer_paint paint = tracer_paint_at(s->model, s->ramps, at, light_at(s, at));
	return color_index(paint.ramp, nearest_shade(paint.level));
}

static tracer_vec3 ground_under(const scene *s, int32_t x, int32_t y)
{
	const tracer_vec2 center = { .x = (double)x + k_half, .y = (double)y + k_half };
	const tracer_vec3 on_origin_plane = tracer_unproject(s->camera, center, 0.0);
	const double depth = (s->model->ground - on_origin_plane.xyz[AXIS_Z]) / s->camera->view.xyz[AXIS_Z];
	return tracer_unproject(s->camera, center, depth);
}

static bool ground_shadowed(const scene *s, int32_t x, int32_t y)
{
	const tracer_vec3 up = { { 0.0, 0.0, 1.0 } };
	return (bool)(rays_blocked(s, ground_under(s, x, y), up) >= SHADOWING_RAYS);
}

static tracer_screen_box grown(tracer_screen_box box, tracer_vec2 at)
{
	return (tracer_screen_box){
		.min = { .x = at.x < box.min.x ? at.x : box.min.x, .y = at.y < box.min.y ? at.y : box.min.y },
		.max = { .x = at.x > box.max.x ? at.x : box.max.x, .y = at.y > box.max.y ? at.y : box.max.y },
	};
}

/* A shadowed ground point is a corner hull point moved back along a shadow
 * ray to just above the ground, then down by the lift that rays_blocked adds,
 * so these points' hull holds it. */
tracer_screen_box tracer_shadow_bounds(const tracer_model *model, const tracer_camera *camera)
{
	tracer_vec3 corners[TRACER_MAX_CORNERS];
	const int32_t count = tracer_model_corners(model, corners);
	const light l = light_for(camera->turn);
	const tracer_vec3 down = { { 0.0, 0.0, -k_shadow_lift_m } };
	const double lifted_ground = model->ground + k_shadow_lift_m;
	tracer_screen_box box = { .min = { DBL_MAX, DBL_MAX }, .max = { -DBL_MAX, -DBL_MAX } };
	for (int32_t i = 0; i < count; i++) {
		for (int32_t r = 0; r < TRACER_SHADOW_RAYS; r++) {
			const double back = (corners[i].xyz[AXIS_Z] - lifted_ground) / l.ray[r].xyz[AXIS_Z];
			const tracer_vec3 lifted = combine(1.0, corners[i], -back, l.ray[r]);
			box = grown(box, tracer_project(camera, combine(1.0, lifted, 1.0, down)));
		}
	}
	return box;
}

static double ray_start(const tracer_model *model, const tracer_camera *camera)
{
	tracer_vec3 corners[TRACER_MAX_CORNERS];
	const int32_t count = tracer_model_corners(model, corners);
	double nearest = DBL_MAX;
	for (int32_t i = 0; i < count; i++) {
		const double depth = dot(camera->view, corners[i]);
		nearest = depth < nearest ? depth : nearest;
	}
	return nearest - k_ray_lead_m;
}

static bool see_through(const tracer_cell *cell, int32_t row, int32_t col)
{
	if (row < 0 || col < 0 || row >= cell->height || col >= cell->width) {
		return true;
	}
	return (bool)(cell->color[(row * cell->stride) + col] == CORE_PALETTE_TRANSPARENT);
}

static bool on_silhouette(const tracer_cell *cell, int32_t row, int32_t col)
{
	return (bool)(see_through(cell, row - 1, col) || see_through(cell, row + 1, col) ||
		see_through(cell, row, col - 1) || see_through(cell, row, col + 1));
}

static bool see_through_at(const tracer_cell *cell, int32_t row, int32_t col, pixel_step step, int32_t steps)
{
	return see_through(cell, row + (step.rows * steps), col + (step.cols * steps));
}

static bool keeps_light(const tracer_cell *cell, int32_t row, int32_t col)
{
	for (size_t a = 0; a < sizeof k_near_sides / sizeof k_near_sides[0]; a++) {
		if (!see_through_at(cell, row, col, k_near_sides[a], NEAR_NEIGHBOUR)) {
			continue;
		}
		for (int32_t far = 1; far <= THIN_PART_PIXELS; far++) {
			if (see_through_at(cell, row, col, k_near_sides[a], far)) {
				return true;
			}
		}
	}
	return false;
}

void tracer_outline(const tracer_cell *cell, uint8_t ink, const bool glowing[CORE_PALETTE_MAX_COLORS])
{
	for (int32_t row = 0; row < cell->height; row++) {
		for (int32_t col = 0; col < cell->width; col++) {
			uint8_t *color = &cell->color[(row * cell->stride) + col];
			if (*color == CORE_PALETTE_TRANSPARENT || glowing[*color] || !on_silhouette(cell, row, col) ||
				keeps_light(cell, row, col)) {
				continue;
			}
			*color = ink;
		}
	}
}

static void mark_glowing(const tracer_model *model, const tracer_ramps *ramps, bool glowing[CORE_PALETTE_MAX_COLORS])
{
	for (int32_t m = 0; m < model->material_count; m++) {
		if (!core_str_eq(model->material_ramp[m], k_tracer_fire_ramp)) {
			continue;
		}
		for (int32_t shade = 0; shade < CORE_PALETTE_SHADES; shade++) {
			glowing[color_index(ramps->material[m], shade)] = true;
		}
	}
}

void tracer_render(
	const tracer_model *model, const tracer_ramps *ramps, const tracer_camera *camera, const tracer_cell *cell)
{
	assert(cell->width > 0 && cell->height > 0 && cell->width <= cell->stride);
	assert(cell->color != NULL && cell->shadow != NULL);
	const scene s = {
		.model = model,
		.ramps = ramps,
		.camera = camera,
		.ray_start = ray_start(model, camera),
		.light = light_for(camera->turn),
	};
	const uint8_t ground_shadow = color_index(ramps->grey, DARKEST_SHADE);
	for (int32_t row = 0; row < cell->height; row++) {
		for (int32_t col = 0; col < cell->width; col++) {
			const int32_t x = col - cell->anchor_x;
			const int32_t y = row - cell->anchor_y;
			const int32_t at = (row * cell->stride) + col;
			tracer_surface hit;
			cell->color[at] = pixel_surface(&s, x, y, &hit) ? surface_color(&s, &hit) : CORE_PALETTE_TRANSPARENT;
			cell->shadow[at] = ground_shadowed(&s, x, y) ? ground_shadow : CORE_PALETTE_TRANSPARENT;
		}
	}
	if (!model->outline) {
		return;
	}
	bool glowing[CORE_PALETTE_MAX_COLORS] = { false };
	mark_glowing(model, ramps, glowing);
	tracer_outline(cell, ground_shadow, glowing);
}
