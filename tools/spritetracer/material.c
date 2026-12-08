#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "core/str.h"
#include "spritetracer/tracer.h"

enum {
	CAMO_LAYER = TRACER_WEATHERING_COUNT,
	CUBE_CORNERS = 8,
	SHADE_STEPS = TRACER_SHADES - 1,
};

/* lowbias32, Chris Wellons's 32-bit integer hash. */
static const uint32_t k_hash_wide_shift = 16U;
static const uint32_t k_hash_narrow_shift = 15U;
static const uint32_t k_hash_first_multiplier = 0x7feb352dU;
static const uint32_t k_hash_second_multiplier = 0x846ca68bU;

static const double k_unit_per_hash = 0x1p-32;
static const double k_lattice_limit = 0x1p62;
static const double k_half = 0.5;
static const double k_shade_steps = SHADE_STEPS;
static const double k_camo_cell_m = 0.6;

static uint32_t mix(uint32_t h)
{
	h ^= h >> k_hash_wide_shift;
	h *= k_hash_first_multiplier;
	h ^= h >> k_hash_narrow_shift;
	h *= k_hash_second_multiplier;
	h ^= h >> k_hash_wide_shift;
	return h;
}

static double lattice_value(uint32_t seed, uint32_t layer, const int64_t cell[TRACER_AXES])
{
	uint32_t h = mix(seed ^ mix(layer));
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		h = mix(h ^ (uint32_t)(uint64_t)cell[axis]);
	}
	return (double)h * k_unit_per_hash;
}

/* From 0 to 1, blended linearly between the values at the lattice points,
 * which sit at whole coordinates. */
static double value_noise(uint32_t seed, uint32_t layer, tracer_vec3 at)
{
	int64_t base[TRACER_AXES];
	double frac[TRACER_AXES];
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		const double whole = floor(at.xyz[axis]);
		assert(whole > -k_lattice_limit && whole < k_lattice_limit);
		base[axis] = (int64_t)whole;
		frac[axis] = at.xyz[axis] - whole;
	}
	double sum = 0.0;
	for (uint32_t corner = 0; corner < CUBE_CORNERS; corner++) {
		int64_t cell[TRACER_AXES];
		double weight = 1.0;
		for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
			const bool far = (bool)((corner >> (uint32_t)axis) & 1U);
			cell[axis] = base[axis] + (far ? 1 : 0);
			weight *= far ? frac[axis] : 1.0 - frac[axis];
		}
		sum += weight * lattice_value(seed, layer, cell);
	}
	return sum;
}

static tracer_vec3 in_cells(tracer_vec3 v, double cell_m)
{
	tracer_vec3 out;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		out.xyz[i] = v.xyz[i] / cell_m;
	}
	return out;
}

static tracer_vec3 to_part(const tracer_affine *from_model, tracer_vec3 point)
{
	tracer_vec3 out;
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		out.xyz[row] = from_model->rows[row][TRACER_TRANSLATION];
		for (int32_t col = 0; col < TRACER_AXES; col++) {
			out.xyz[row] += from_model->rows[row][col] * point.xyz[col];
		}
	}
	return out;
}

tracer_paint tracer_paint_at(
	const tracer_model *model, const tracer_ramps *ramps, const tracer_surface *at, double light)
{
	assert(light >= 0.0 && light <= 1.0);
	const int32_t m = model->part_material[at->part];
	assert(!core_str_eq(model->material_ramp[m], k_tracer_fire_ramp));
	const tracer_vec3 local = to_part(&model->part_from_model[at->part], at->point);
	const double level = light * k_shade_steps;
	const bool second_color = (bool)(model->material_pattern[m] == TRACER_PATTERN_CAMO &&
		value_noise(model->material_seed[m], CAMO_LAYER, in_cells(local, k_camo_cell_m)) < k_half);
	return (tracer_paint){ .ramp = second_color ? ramps->pattern[m] : ramps->material[m], .level = level };
}
