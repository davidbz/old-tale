#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define MODEL_HEAD \
	"[model]\nversion = 1\nground = 0\n" \
	"[material m]\nramp = grey\npattern = solid\nseed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\nsoot = 0\n" \
	"[part p]\nmaterial = m\n"
#define PART(shape, size, transform) MODEL_HEAD "shape = " shape "\nsize = " size "\ntransform = " transform "\n"
#define IDENTITY "1 0 0 0 0 1 0 0 0 0 1 0"

#define MISS (-1.0)
#define SLOPE 0.70710678118654752440
#define ELLIPSE_X 0.83205029433784336
#define ELLIPSE_Y 0.55470019622522912
#define SHEAR_X (-0.89442719099991587856)
#define SHEAR_Y 0.44721359549995793928
#define TINY "0.0001 0.0001 0.0001"
#define SHRINK "0.0001 0 0 0 0 0.0001 0 0 0 0 0.0001 0"
#define FAR_TINY_T 999.999999995

enum {
	NO_FAILED_CASE = -1,
};

typedef struct hit_case {
	const char *model;
	double origin[TRACER_AXES];
	double dir[TRACER_AXES];
	double t;
	double normal[TRACER_AXES];
} hit_case;

static const char k_box[] = PART("box", "2 2 2", IDENTITY);
static const char k_cylinder[] = PART("cylinder", "2 4 2", IDENTITY);
static const char k_ellipsoid[] = PART("ellipsoid", "2 4 6", IDENTITY);
static const char k_wedge[] = PART("wedge", "2 2 2", IDENTITY);
static const char k_turned_box[] = PART("box", "2 4 6", "0 -1 0 10 1 0 0 0 0 0 1 0");
static const char k_sheared_box[] = PART("box", "2 2 2", "1 0.5 0 0 0 1 0 0 0 0 1 0");
static const char k_tiny_cylinder[] = PART("cylinder", TINY, SHRINK);
static const char k_tiny_ellipsoid[] = PART("ellipsoid", TINY, SHRINK);

static const hit_case k_cases[] = {
	{ k_box, { -5, 0, 0 }, { 1, 0, 0 }, 4, { -1, 0, 0 } },
	{ k_box, { 0.5, 0.5, 9 }, { 0, 0, -2 }, 4, { 0, 0, 1 } },
	{ k_box, { 0, 0, 0 }, { 0, 1, 0 }, 1, { 0, 1, 0 } },
	{ k_box, { -5, 2, 0 }, { 1, 0, 0 }, MISS, { 0 } },
	{ k_box, { -5, 1, 1 }, { 1, 0, 0 }, 4, { -1, 0, 0 } },
	{ k_box, { 1, 0, 0 }, { 1, 0, 0 }, MISS, { 0 } },
	{ k_cylinder, { 0, -5, 0 }, { 0, 1, 0 }, 3, { 0, -1, 0 } },
	{ k_cylinder, { 0, 0, 5 }, { 0, 0, -1 }, 4, { 0, 0, 1 } },
	{ k_cylinder, { 0.9, 1.9, 5 }, { 0, 0, -1 }, MISS, { 0 } },
	{ k_cylinder, { -5, 0, 1.5 }, { 1, 0, 0 }, MISS, { 0 } },
	{ k_cylinder, { -5, 0, 1 }, { 1, 0, 0 }, 4, { -1, 0, 0 } },
	{ k_cylinder, { -5, 2, 0 }, { 1, 0, 0 }, 5, { 0, 1, 0 } },
	{ k_cylinder, { 0, 0, 0 }, { 1, 0, 0 }, 1, { 1, 0, 0 } },
	{ k_cylinder, { 0, 0, 0 }, { 0, 0, 1 }, 1, { 0, 0, 1 } },
	{ k_tiny_cylinder, { -1000, 0, 0 }, { 1, 0, 0 }, FAR_TINY_T, { -1, 0, 0 } },
	{ k_ellipsoid, { 0, 0, 10 }, { 0, 0, -1 }, 7, { 0, 0, 1 } },
	{ k_ellipsoid, { 5, 1.6, 0 }, { -1, 0, 0 }, 4.4, { ELLIPSE_X, ELLIPSE_Y, 0 } },
	{ k_ellipsoid, { -5, 0, 3.5 }, { 1, 0, 0 }, MISS, { 0 } },
	{ k_ellipsoid, { -5, 0, 3 }, { 1, 0, 0 }, 5, { 0, 0, 1 } },
	{ k_ellipsoid, { 0, 0, 0 }, { 0, 1, 0 }, 2, { 0, 1, 0 } },
	{ k_tiny_ellipsoid, { -1000, 0, 0 }, { 1, 0, 0 }, FAR_TINY_T, { -1, 0, 0 } },
	{ k_wedge, { -5, 0, 0 }, { 1, 0, 0 }, 4, { -1, 0, 0 } },
	{ k_wedge, { 0, 0, 5 }, { 0, 0, -1 }, 5, { SLOPE, 0, SLOPE } },
	{ k_wedge, { 5, 0, 0.5 }, { -1, 0, 0 }, 5.5, { SLOPE, 0, SLOPE } },
	{ k_wedge, { 0.5, 0, -5 }, { 0, 0, 1 }, 4, { 0, 0, -1 } },
	{ k_wedge, { 0.5, -5, 0.5 }, { 0, 1, 0 }, MISS, { 0 } },
	{ k_wedge, { 5, 0, 1.5 }, { -1, 0, 0 }, MISS, { 0 } },
	{ k_wedge, { 5, 0, 1 }, { -1, 0, 0 }, 6, { SLOPE, 0, SLOPE } },
	{ k_wedge, { 0, 0, -0.5 }, { 0, 0, 1 }, 0.5, { SLOPE, 0, SLOPE } },
	{ k_wedge, { 0, 0, 0 }, { 0, 0, 1 }, MISS, { 0 } },
	{ k_turned_box, { 0, 0, 0 }, { 1, 0, 0 }, 8, { -1, 0, 0 } },
	{ k_turned_box, { 10, -5, 0 }, { 0, 1, 0 }, 4, { 0, -1, 0 } },
	{ k_sheared_box, { -5, 0, 0 }, { 1, 0, 0 }, 4, { SHEAR_X, SHEAR_Y, 0 } },
};

static const double k_tolerance = 1e-12;
static const double k_untouched_t = -7.0;

static bool near(double a, double b)
{
	return (bool)(((a - b) <= k_tolerance) && ((b - a) <= k_tolerance));
}

static bool near_vec3(tracer_vec3 a, const double *b)
{
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		if (!near(a.xyz[i], b[i])) {
			return false;
		}
	}
	return true;
}

static tracer_vec3 vec3(const double *xyz)
{
	tracer_vec3 v;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		v.xyz[i] = xyz[i];
	}
	return v;
}

static int check_case(const hit_case *c)
{
	tracer_model model;
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(c->model, (int32_t)strlen(c->model), &model, &line), OT_OK);
	const tracer_ray ray = { .origin = vec3(c->origin), .dir = vec3(c->dir) };
	tracer_hit hit = { .t = k_untouched_t };
	const bool hits = tracer_part_hit(&model, 0, &ray, &hit);
	OT_EXPECT(hits == (bool)(c->t != MISS));
	OT_EXPECT(near(hit.t, hits ? c->t : k_untouched_t));
	OT_EXPECT(!hits || near_vec3(hit.normal, c->normal));
	return 0;
}

static int test_each_ray_hits_at_its_distance_and_normal(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_cases); i++) {
		const int64_t failed_case = check_case(&k_cases[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_ray_hits_at_its_distance_and_normal),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
