#include <assert.h>
#include <math.h>
#include <stdbool.h>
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
	CUBE_CORNERS = 8,
	SHADE_STEPS = CORE_PALETTE_SHADES - 1,
	DUST_DARKEST_SHADE = CORE_PALETTE_SHADES / 2,
};

/* lowbias32, Chris Wellons's 32-bit integer hash. */
static const uint32_t k_hash_wide_shift = 16U;
static const uint32_t k_hash_narrow_shift = 15U;
static const uint32_t k_hash_first_multiplier = 0x7feb352dU;
static const uint32_t k_hash_second_multiplier = 0x846ca68bU;

static const double k_unit_per_hash = 0x1p-32;
static const double k_lattice_limit = 0x1p62;
static const double k_shade_steps = SHADE_STEPS;
static const double k_dust_darkest_shade = DUST_DARKEST_SHADE;
static const double k_camo_cell_m = 1.8;
static const double k_camo_share = 0.3;
static const double k_scorch_cell_m = 0.3;
static const double k_mud_cell_m = 0.2;
static const double k_mud_reach_m = 1.2;
static const double k_dust_cell_m = 0.6;
static const double k_rust_width_m = 0.12;
static const double k_rust_length_m = 0.5;
static const double k_soot_cell_m = 0.25;
static const double k_soot_darkest_shade = 1.0;
static const double k_soot_brightest_shade = 4.4;

const tracer_noise_layer k_tracer_weathering_layer[TRACER_WEATHERING_COUNT] = {
	[TRACER_WEATHERING_MUD] = TRACER_LAYER_MUD,
	[TRACER_WEATHERING_DUST] = TRACER_LAYER_DUST,
	[TRACER_WEATHERING_RUST] = TRACER_LAYER_RUST,
	[TRACER_WEATHERING_SCORCH] = TRACER_LAYER_SCORCH,
	[TRACER_WEATHERING_SOOT] = TRACER_LAYER_SOOT,
};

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

static double dot(tracer_vec3 a, tracer_vec3 b)
{
	double sum = 0.0;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		sum += a.xyz[i] * b.xyz[i];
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

/* Rust cells long along the model's up, as seen in part space, so that
 * streaks run down the part whichever way it is turned. */
static tracer_vec3 in_streak_cells(const tracer_affine *from_model, tracer_vec3 local)
{
	tracer_vec3 up;
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		up.xyz[row] = from_model->rows[row][AXIS_Z];
	}
	const double along = dot(local, up) / dot(up, up);
	tracer_vec3 out;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		const double down_the_streak = along * up.xyz[i];
		out.xyz[i] = ((local.xyz[i] - down_the_streak) / k_rust_width_m) + (down_the_streak / k_rust_length_m);
	}
	return out;
}

static double mud_share(double height_m)
{
	if (height_m >= k_mud_reach_m) {
		return 0.0;
	}
	return 1.0 - (height_m / k_mud_reach_m);
}

static bool covered(
	const tracer_model *model, int32_t material, tracer_weathering kind, tracer_vec3 cells, double share)
{
	const double amount = model->material_weathering[material][kind] * share;
	const uint32_t layer = (uint32_t)k_tracer_weathering_layer[kind];
	return (bool)(value_noise(model->material_seed[material], layer, cells) < amount);
}

static tracer_paint unweathered(
	const tracer_model *model, const tracer_ramps *ramps, int32_t m, tracer_vec3 local, double level)
{
	const bool second_color = (bool)(model->material_pattern[m] == TRACER_PATTERN_CAMO &&
		value_noise(model->material_seed[m], TRACER_LAYER_CAMO, in_cells(local, k_camo_cell_m)) < k_camo_share);
	return (tracer_paint){ .ramp = second_color ? ramps->pattern[m] : ramps->material[m], .level = level };
}

static double soot_level(double light)
{
	const double direct = light * light;
	return k_soot_darkest_shade + (direct * (k_soot_brightest_shade - k_soot_darkest_shade));
}

tracer_paint tracer_paint_at(
	const tracer_model *model, const tracer_ramps *ramps, const tracer_surface *at, double light)
{
	assert(light >= 0.0 && light <= 1.0);
	const int32_t m = model->part_material[at->part];
	assert(!core_str_eq(model->material_ramp[m], k_tracer_fire_ramp));
	const tracer_affine *from_model = &model->part_from_model[at->part];
	const tracer_vec3 local = to_part(from_model, at->point);
	const double level = light * k_shade_steps;
	if (covered(model, m, TRACER_WEATHERING_SOOT, in_cells(local, k_soot_cell_m), 1.0)) {
		return (tracer_paint){ .ramp = ramps->grey, .level = soot_level(light) };
	}
	if (covered(model, m, TRACER_WEATHERING_SCORCH, in_cells(local, k_scorch_cell_m), 1.0)) {
		const double unburnt = 1.0 - model->material_weathering[m][TRACER_WEATHERING_SCORCH];
		return (tracer_paint){ .ramp = ramps->grey, .level = level * unburnt };
	}
	const double height_m = at->point.xyz[AXIS_Z] - model->ground;
	if (covered(model, m, TRACER_WEATHERING_MUD, in_cells(local, k_mud_cell_m), mud_share(height_m))) {
		return (tracer_paint){ .ramp = ramps->mud, .level = level };
	}
	if (covered(model, m, TRACER_WEATHERING_DUST, in_cells(local, k_dust_cell_m), at->normal.xyz[AXIS_Z])) {
		const double dust_level = k_dust_darkest_shade + (light * (k_shade_steps - k_dust_darkest_shade));
		return (tracer_paint){ .ramp = ramps->mud, .level = dust_level };
	}
	if (covered(model, m, TRACER_WEATHERING_RUST, in_streak_cells(from_model, local), 1.0)) {
		return (tracer_paint){ .ramp = ramps->rust, .level = level };
	}
	return unweathered(model, ramps, m, local, level);
}
