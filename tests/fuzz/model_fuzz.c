#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "fuzz_target.h"
#include "spritetracer/tracer.h"

enum {
	SENTINEL_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
};

enum {
	AXIS_X,
	AXIS_Y,
	AXIS_Z,
};

static const double k_inverse_tolerance = 1e-12;

static const char k_table_errors[] = "OT_ERR_TBL_";
static const char k_model_errors[] = "OT_ERR_MODEL_";

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "model_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool starts_with(const char *text, const char *prefix)
{
	return (bool)(strncmp(text, prefix, strlen(prefix)) == 0);
}

static bool is_name_in(core_str name, const uint8_t *data, size_t size)
{
	const uint8_t *start = (const uint8_t *)name.ptr;
	return (bool)(name.len > 0 && start >= data && start + name.len <= data + size);
}

static void check_parts(const tracer_model *model)
{
	if (model->part_count < 1 || model->part_count > TRACER_MAX_PARTS) {
		fail("a model has from 1 to TRACER_MAX_PARTS parts", OT_OK);
	}
	for (int32_t i = 0; i < model->part_count; i++) {
		if (model->part_shape[i] < TRACER_SHAPE_BOX || model->part_shape[i] > TRACER_SHAPE_WEDGE) {
			fail("a part has one of the four shapes", OT_OK);
		}
		if (model->part_material[i] < 0 || model->part_material[i] >= model->material_count) {
			fail("a part's material is one of the model's materials", OT_OK);
		}
		for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
			if (!(model->part_half_size[i].xyz[axis] > 0)) {
				fail("a part's size is above 0", OT_OK);
			}
		}
	}
}

static double magnitude(double x)
{
	return x < 0 ? -x : x;
}

static double determinant(const tracer_affine *m)
{
	const double *x = m->rows[AXIS_X];
	const double *y = m->rows[AXIS_Y];
	const double *z = m->rows[AXIS_Z];
	return (x[AXIS_X] * ((y[AXIS_Y] * z[AXIS_Z]) - (y[AXIS_Z] * z[AXIS_Y]))) +
		(x[AXIS_Y] * ((y[AXIS_Z] * z[AXIS_X]) - (y[AXIS_X] * z[AXIS_Z]))) +
		(x[AXIS_Z] * ((y[AXIS_X] * z[AXIS_Y]) - (y[AXIS_Y] * z[AXIS_X])));
}

static void check_rotation(const tracer_affine *to_model)
{
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		for (int32_t col = 0; col < TRACER_AXES; col++) {
			const double r = to_model->rows[row][col];
			if (!(r >= -1 && r <= 1)) {
				fail("a rotation entry is from -1 to 1", OT_OK);
			}
		}
	}
	if (!(determinant(to_model) > 0)) {
		fail("a rotation's determinant is above 0", OT_OK);
	}
}

/* Rounding error in a sum of products grows with the size of its terms,
 * and a near-singular rotation has inverse entries near 10^12, so the
 * tolerance is relative to the terms. */
static bool undoes(const tracer_affine *from_model, const tracer_affine *to_model, int32_t row, int32_t col)
{
	double product = col == TRACER_TRANSLATION ? from_model->rows[row][TRACER_TRANSLATION] : 0.0;
	double terms = magnitude(product);
	for (int32_t k = 0; k < TRACER_AXES; k++) {
		const double term = from_model->rows[row][k] * to_model->rows[k][col];
		product += term;
		terms += magnitude(term);
	}
	const double identity = row == col ? 1.0 : 0.0;
	return magnitude(product - identity) <= k_inverse_tolerance * terms;
}

static void check_inverse(const tracer_affine *from_model, const tracer_affine *to_model)
{
	for (int32_t row = 0; row < TRACER_AXES; row++) {
		for (int32_t col = 0; col < TRACER_AFFINE_COLUMNS; col++) {
			if (!undoes(from_model, to_model, row, col)) {
				fail("part_from_model times part_to_model is the identity", OT_OK);
			}
		}
	}
}

static void check_transforms(const tracer_model *model)
{
	for (int32_t i = 0; i < model->part_count; i++) {
		check_rotation(&model->part_to_model[i]);
		check_inverse(&model->part_from_model[i], &model->part_to_model[i]);
	}
}

static void check_glow(const tracer_model *model, int32_t i)
{
	if (model->material_pattern[i] != TRACER_PATTERN_SOLID) {
		fail("a fire material is solid", OT_OK);
	}
	if (model->material_fire_shade[i] < 0 || model->material_fire_shade[i] > TRACER_FIRE_SHADE_MAX) {
		fail("a fire material's shade is from 0 to 7", OT_OK);
	}
	for (int32_t w = 0; w < TRACER_WEATHERING_COUNT; w++) {
		if (model->material_weathering[i][w] != 0) {
			fail("a fire material has no weathering", OT_OK);
		}
	}
}

static void check_lit(const tracer_model *model, int32_t i, const uint8_t *data, size_t size)
{
	const bool camo = (bool)(model->material_pattern[i] == TRACER_PATTERN_CAMO);
	const core_str pattern_ramp = model->material_pattern_ramp[i];
	if (camo != is_name_in(pattern_ramp, data, size) || (!camo && pattern_ramp.len != 0)) {
		fail("a material has a pattern ramp in the input exactly when it is camo", OT_OK);
	}
	if (core_str_eq(pattern_ramp, k_tracer_fire_ramp) || model->material_fire_shade[i] != 0) {
		fail("a lit material has no fire", OT_OK);
	}
	for (int32_t w = 0; w < TRACER_WEATHERING_COUNT; w++) {
		if (!(model->material_weathering[i][w] >= 0 && model->material_weathering[i][w] <= 1)) {
			fail("a weathering amount is from 0 to 1", OT_OK);
		}
	}
}

static void check_materials(const tracer_model *model, const uint8_t *data, size_t size)
{
	if (model->material_count < 0 || model->material_count > TRACER_MAX_MATERIALS) {
		fail("a model has from 0 to TRACER_MAX_MATERIALS materials", OT_OK);
	}
	for (int32_t i = 0; i < model->material_count; i++) {
		if (!is_name_in(model->material_ramp[i], data, size)) {
			fail("a material's ramp is a name in the input", OT_OK);
		}
		if (core_str_eq(model->material_ramp[i], k_tracer_fire_ramp)) {
			check_glow(model, i);
			continue;
		}
		check_lit(model, i, data, size);
	}
}

static void check_points(const tracer_model *model, const uint8_t *data, size_t size)
{
	if (model->point_count < 0 || model->point_count > TRACER_MAX_POINTS) {
		fail("a model has from 0 to TRACER_MAX_POINTS points", OT_OK);
	}
	for (int32_t i = 0; i < model->point_count; i++) {
		if (!is_name_in(model->point_name[i], data, size)) {
			fail("a point's name is in the input", OT_OK);
		}
		if (model->point_kind[i] < TRACER_POINT_MOUNT || model->point_kind[i] > TRACER_POINT_SMOKE) {
			fail("a point has one of the four kinds", OT_OK);
		}
	}
}

static bool is_untouched(const void *object, size_t size)
{
	const uint8_t *bytes = object;
	for (size_t i = 0; i < size; i++) {
		if (bytes[i] != UNTOUCHED_BYTE) {
			return false;
		}
	}
	return true;
}

static int32_t line_count(const uint8_t *data, size_t size)
{
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	return lines;
}

static void check_error(ot_err err, int32_t error_line, const uint8_t *data, size_t size)
{
	const char *name = ot_err_str(err);
	if (!starts_with(name, k_table_errors) && !starts_with(name, k_model_errors)) {
		fail("the loader returns only table and model errors", err);
	}
	if (error_line < 1 || error_line > line_count(data, size)) {
		fail("an error names a line of the input", err);
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	tracer_model model;
	memset(&model, UNTOUCHED_BYTE, sizeof(model));
	int32_t error_line = SENTINEL_LINE;
	const ot_err err = tracer_model_load((const char *)data, (int32_t)size, &model, &error_line);
	if (err != OT_OK) {
		check_error(err, error_line, data, size);
		if (!is_untouched(&model, sizeof(model))) {
			fail("an error leaves the model untouched", err);
		}
		return 0;
	}
	if (error_line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_parts(&model);
	check_transforms(&model);
	check_materials(&model, data, size);
	check_points(&model, data, size);
	return 0;
}
