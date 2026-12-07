#ifndef TRACER_H
#define TRACER_H

#include <stdint.h>

#include "core/ot_err.h"
#include "core/str.h"

enum {
	TRACER_MAX_POINTS = 32,
	TRACER_AXES = 3,
};

typedef enum tracer_point_kind {
	TRACER_POINT_MOUNT,
	TRACER_POINT_MUZZLE,
	TRACER_POINT_FIRE,
	TRACER_POINT_SMOKE,
} tracer_point_kind;

typedef struct tracer_vec3 {
	double xyz[TRACER_AXES];
} tracer_vec3;

typedef struct tracer_model {
	double ground;

	int32_t point_count;
	core_str point_name[TRACER_MAX_POINTS];
	tracer_point_kind point_kind[TRACER_MAX_POINTS];
	tracer_vec3 point_at[TRACER_MAX_POINTS];
} tracer_model;

/* Reads the [model] and [point] sections of a model file
 * (docs/asset-formats.md). Names are views into text, so text must outlive
 * out. On failure, out is untouched and *error_line is the 1-based line at
 * fault, or 1 when the file lacks its [model] section. On success,
 * *error_line is untouched. */
OT_MUST_USE ot_err tracer_model_load(const char *text, int32_t len, tracer_model *out, int32_t *error_line);

#endif
