#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define BOX_AT_ORIGIN \
	"[model]\nversion = 1\nground = 0\n" \
	"[material m]\nramp = grey\npattern = solid\nseed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\nsoot = 0\n" \
	"[part p]\nmaterial = m\nshape = box\nsize = 2 2 2\ntransform = 1 0 0 0 0 1 0 0 0 0 1 0\n"

enum {
	AXIS_X,
	AXIS_Y,
	AXIS_Z,
};

enum {
	NO_FAILED_CASE = -1,
	NORTH = 0,
	EAST = 8,
	QUARTER_TURN = 8,
};

typedef struct offset_case {
	tracer_vec3 point;
	tracer_vec2 at;
	int64_t x;
	int64_t y;
} offset_case;

typedef struct pixel_case {
	int32_t x;
	int32_t y;
	double normal_z;
} pixel_case;

/* cos and sin of d × 11.25°, correctly rounded, as tools/assets/turn_reference.py
 * prints them. */
static const tracer_turn k_turns[TRACER_DIRECTIONS] = {
	{ 0x1p+0, 0x0p+0 },
	{ 0x1.f6297cff75cbp-1, 0x1.8f8b83c69a60bp-3 },
	{ 0x1.d906bcf328d46p-1, 0x1.87de2a6aea963p-2 },
	{ 0x1.a9b66290ea1a3p-1, 0x1.1c73b39ae68c8p-1 },
	{ 0x1.6a09e667f3bcdp-1, 0x1.6a09e667f3bcdp-1 },
	{ 0x1.1c73b39ae68c8p-1, 0x1.a9b66290ea1a3p-1 },
	{ 0x1.87de2a6aea963p-2, 0x1.d906bcf328d46p-1 },
	{ 0x1.8f8b83c69a60bp-3, 0x1.f6297cff75cbp-1 },
	{ 0x0p+0, 0x1p+0 },
	{ -0x1.8f8b83c69a60bp-3, 0x1.f6297cff75cbp-1 },
	{ -0x1.87de2a6aea963p-2, 0x1.d906bcf328d46p-1 },
	{ -0x1.1c73b39ae68c8p-1, 0x1.a9b66290ea1a3p-1 },
	{ -0x1.6a09e667f3bcdp-1, 0x1.6a09e667f3bcdp-1 },
	{ -0x1.a9b66290ea1a3p-1, 0x1.1c73b39ae68c8p-1 },
	{ -0x1.d906bcf328d46p-1, 0x1.87de2a6aea963p-2 },
	{ -0x1.f6297cff75cbp-1, 0x1.8f8b83c69a60bp-3 },
	{ -0x1p+0, 0x0p+0 },
	{ -0x1.f6297cff75cbp-1, -0x1.8f8b83c69a60bp-3 },
	{ -0x1.d906bcf328d46p-1, -0x1.87de2a6aea963p-2 },
	{ -0x1.a9b66290ea1a3p-1, -0x1.1c73b39ae68c8p-1 },
	{ -0x1.6a09e667f3bcdp-1, -0x1.6a09e667f3bcdp-1 },
	{ -0x1.1c73b39ae68c8p-1, -0x1.a9b66290ea1a3p-1 },
	{ -0x1.87de2a6aea963p-2, -0x1.d906bcf328d46p-1 },
	{ -0x1.8f8b83c69a60bp-3, -0x1.f6297cff75cbp-1 },
	{ 0x0p+0, -0x1p+0 },
	{ 0x1.8f8b83c69a60bp-3, -0x1.f6297cff75cbp-1 },
	{ 0x1.87de2a6aea963p-2, -0x1.d906bcf328d46p-1 },
	{ 0x1.1c73b39ae68c8p-1, -0x1.a9b66290ea1a3p-1 },
	{ 0x1.6a09e667f3bcdp-1, -0x1.6a09e667f3bcdp-1 },
	{ 0x1.a9b66290ea1a3p-1, -0x1.1c73b39ae68c8p-1 },
	{ 0x1.d906bcf328d46p-1, -0x1.87de2a6aea963p-2 },
	{ 0x1.f6297cff75cbp-1, -0x1.8f8b83c69a60bp-3 },
};

static const tracer_vec3 k_tile_corners[] = { { { 2, 2, 0 } }, { { 2, -2, 0 } }, { { -2, -2, 0 } }, { { -2, 2, 0 } } };
static const tracer_vec2 k_diamond[] = { { 0, -16 }, { 32, 0 }, { 0, 16 }, { -32, 0 } };
static const tracer_vec2 k_north_tile_edge = { 32, -16 };
static const tracer_vec2 k_east_tile_edge = { 32, 16 };
/* The second meter reaches furthest across the screen only in the last direction. */
static const tracer_vec3 k_meters[] = {
	{ { 1, 0, 0 } },
	{ { 0.555570233019602224742831, -0.8314696123025452370787885, 0 } },
};
static const tracer_vec3 k_tile_ahead = { { 4, 0, 0 } };
static const tracer_vec3 k_pole[] = { { { 0, 0, 0 } }, { { 0, 0, 1 } } };
static const tracer_vec3 k_points[] = { { { 1.5, -0.25, 0.75 } }, { { -2, 3, 1 } }, { { 0.3, 0.7, -0.2 } } };
static const pixel_case k_pixels[] = { { 0, 0, 0 }, { -3, 2, 0 }, { 0, -10, 1 } };

static const offset_case k_offsets[] = {
	{ { { 0.3125, 0, 0 } }, { 2.5, -1.25 }, 3, -1 },
	{ { { -0.3125, 0, 0 } }, { -2.5, 1.25 }, -3, 1 },
	{ { { 0.0625, 0.0625, 0 } }, { 0, -0.5 }, 0, -1 },
	{ { { -0.0625, -0.0625, 0 } }, { 0, 0.5 }, 0, 1 },
	{ { { 0x1.fffffffffffffp-5, 0, 0 } }, { 0x1.fffffffffffffp-2, -0x1.fffffffffffffp-3 }, 0, 0 },
	{ { { -0x1.fffffffffffffp-5, 0, 0 } }, { -0x1.fffffffffffffp-2, 0x1.fffffffffffffp-3 }, 0, 0 },
};

static const double k_across_px_per_m = 11.313708498984760390;
static const double k_into_px_per_m = 5.6568542494923801952;
static const double k_height_px_per_m = 9.7979589711327123928;
static const double k_sin_30 = 0.5;
static const double k_cos_30_over_root_2 = 0.612372435695794524549321;
static const double k_tolerance = 1e-9;
static const double k_samples_per_side = TRACER_SAMPLES_PER_SIDE;
static const double k_half = 0.5;
static const double k_start_depth_m = -2.0;

static bool near(double a, double b)
{
	return (bool)(((a - b) <= k_tolerance) && ((b - a) <= k_tolerance));
}

static bool near_vec2(tracer_vec2 a, double x, double y)
{
	return (bool)(near(a.x, x) && near(a.y, y));
}

static bool same_bits(double a, double b)
{
	uint64_t a_bits = 0;
	uint64_t b_bits = 0;
	memcpy(&a_bits, &a, sizeof a);
	memcpy(&b_bits, &b, sizeof b);
	return (bool)(a_bits == b_bits);
}

static double dot(tracer_vec3 a, tracer_vec3 b)
{
	return (a.xyz[AXIS_X] * b.xyz[AXIS_X]) + (a.xyz[AXIS_Y] * b.xyz[AXIS_Y]) + (a.xyz[AXIS_Z] * b.xyz[AXIS_Z]);
}

static int test_turns_are_the_correctly_rounded_reference(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		const tracer_turn turn = cameras[d].turn;
		const bool same = (bool)(same_bits(turn.cosine, k_turns[d].cosine) && same_bits(turn.sine, k_turns[d].sine));
		OT_EXPECT_EQ_I64(same ? NO_FAILED_CASE : d, NO_FAILED_CASE);
	}
	return 0;
}

static int test_a_tile_seen_along_its_diagonal_is_a_2_to_1_diamond(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (size_t quarter = 0; quarter < OT_TEST_COUNT(k_diamond); quarter++) {
		const tracer_camera *camera = &cameras[quarter * QUARTER_TURN];
		for (size_t c = 0; c < OT_TEST_COUNT(k_tile_corners); c++) {
			const tracer_vec2 at = tracer_project(camera, k_tile_corners[c]);
			const tracer_vec2 corner = k_diamond[(c + quarter) % OT_TEST_COUNT(k_diamond)];
			OT_EXPECT(at.x == corner.x && at.y == corner.y);
		}
	}
	return 0;
}

static int test_north_faces_up_right_and_east_down_right_along_tile_edges(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	const tracer_vec2 north = tracer_project(&cameras[NORTH], k_tile_ahead);
	const tracer_vec2 east = tracer_project(&cameras[EAST], k_tile_ahead);
	OT_EXPECT(north.x == k_north_tile_edge.x && north.y == k_north_tile_edge.y);
	OT_EXPECT(east.x == k_east_tile_edge.x && east.y == k_east_tile_edge.y);
	return 0;
}

static int test_the_camera_looks_north_west_from_30_degrees_up_at_north(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	const tracer_vec3 view = cameras[NORTH].view;
	OT_EXPECT(near(view.xyz[AXIS_X], k_cos_30_over_root_2) && near(view.xyz[AXIS_Y], k_cos_30_over_root_2));
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		OT_EXPECT(near(cameras[d].view.xyz[AXIS_Z], -k_sin_30));
	}
	return 0;
}

static int test_direction_d_plus_8_is_d_turned_a_quarter_clockwise(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		const tracer_camera *turned = &cameras[(d + QUARTER_TURN) % TRACER_DIRECTIONS];
		for (size_t i = 0; i < OT_TEST_COUNT(k_points); i++) {
			const tracer_vec3 p = k_points[i];
			const tracer_vec3 quarter_clockwise = { { p.xyz[AXIS_Y], -p.xyz[AXIS_X], p.xyz[AXIS_Z] } };
			const tracer_vec2 want = tracer_project(&cameras[d], quarter_clockwise);
			OT_EXPECT(near_vec2(tracer_project(turned, p), want.x, want.y));
		}
	}
	return 0;
}

static int test_unproject_inverts_project(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		for (size_t i = 0; i < OT_TEST_COUNT(k_points); i++) {
			const tracer_vec3 p = k_points[i];
			const tracer_vec3 back =
				tracer_unproject(&cameras[d], tracer_project(&cameras[d], p), dot(cameras[d].view, p));
			OT_EXPECT(near(back.xyz[AXIS_X], p.xyz[AXIS_X]) && near(back.xyz[AXIS_Y], p.xyz[AXIS_Y]) &&
				near(back.xyz[AXIS_Z], p.xyz[AXIS_Z]));
		}
	}
	return 0;
}

static tracer_vec2 sample_center(pixel_case px, int32_t sample)
{
	const int32_t column = sample % TRACER_SAMPLES_PER_SIDE;
	const int32_t row = sample / TRACER_SAMPLES_PER_SIDE;
	return (tracer_vec2){
		.x = px.x + ((column + k_half) / k_samples_per_side),
		.y = px.y + ((row + k_half) / k_samples_per_side),
	};
}

static tracer_vec3 along(const tracer_ray *ray, double t)
{
	tracer_vec3 at;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		at.xyz[i] = ray->origin.xyz[i] + (t * ray->dir.xyz[i]);
	}
	return at;
}

static int check_sample_ray(const tracer_camera *camera, const tracer_model *box, pixel_case px, int32_t sample)
{
	const tracer_ray ray = tracer_sample_ray(camera, k_start_depth_m, px.x, px.y, sample);
	const tracer_vec2 center = sample_center(px, sample);
	OT_EXPECT(near_vec2(tracer_project(camera, ray.origin), center.x, center.y) &&
		near(dot(camera->view, ray.origin), k_start_depth_m));
	tracer_hit hit;
	OT_EXPECT(tracer_part_hit(box, 0, &ray, &hit));
	const tracer_vec3 at = along(&ray, hit.t);
	OT_EXPECT(near(hit.normal.xyz[AXIS_Z], px.normal_z) && near_vec2(tracer_project(camera, at), center.x, center.y) &&
		dot(camera->view, at) < 0.0);
	return 0;
}

static int check_pixel(const tracer_camera *camera, const tracer_model *box, pixel_case px)
{
	for (int32_t s = 0; s < TRACER_SAMPLES; s++) {
		OT_EXPECT_EQ_I64(check_sample_ray(camera, box, px, s) == 0 ? NO_FAILED_CASE : s, NO_FAILED_CASE);
	}
	return 0;
}

static int test_sample_rays_run_through_their_pixel_from_the_camera_side(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	tracer_model box;
	int32_t line = 0;
	OT_EXPECT_EQ_I64(tracer_model_load(BOX_AT_ORIGIN, (int32_t)strlen(BOX_AT_ORIGIN), &box, &line), OT_OK);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		for (size_t p = 0; p < OT_TEST_COUNT(k_pixels); p++) {
			OT_EXPECT(check_pixel(&cameras[d], &box, k_pixels[p]) == 0);
		}
	}
	return 0;
}

static int test_bounds_over_every_direction_span_the_art_direction_scale(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (size_t i = 0; i < OT_TEST_COUNT(k_meters); i++) {
		const tracer_screen_box circle = tracer_bounds(cameras, TRACER_DIRECTIONS, &k_meters[i], 1);
		OT_EXPECT(near_vec2(circle.min, -k_across_px_per_m, -k_into_px_per_m) &&
			near_vec2(circle.max, k_across_px_per_m, k_into_px_per_m));
	}
	const tracer_screen_box pole = tracer_bounds(cameras, TRACER_DIRECTIONS, k_pole, (int32_t)OT_TEST_COUNT(k_pole));
	OT_EXPECT(near_vec2(pole.min, 0.0, -k_height_px_per_m));
	OT_EXPECT(near_vec2(pole.max, 0.0, 0.0));
	return 0;
}

static int check_offset(const tracer_camera *camera, const offset_case *c)
{
	const tracer_vec2 at = tracer_project(camera, c->point);
	OT_EXPECT(at.x == c->at.x && at.y == c->at.y);
	const tracer_pixel_offset offset = tracer_point_offset(camera, c->point);
	OT_EXPECT_EQ_I64(offset.x, c->x);
	OT_EXPECT_EQ_I64(offset.y, c->y);
	return 0;
}

static int test_point_offsets_round_half_away_from_zero(void)
{
	tracer_camera cameras[TRACER_DIRECTIONS];
	tracer_cameras_init(cameras);
	for (size_t i = 0; i < OT_TEST_COUNT(k_offsets); i++) {
		OT_EXPECT(check_offset(&cameras[NORTH], &k_offsets[i]) == 0);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_turns_are_the_correctly_rounded_reference),
	OT_TEST_CASE(test_a_tile_seen_along_its_diagonal_is_a_2_to_1_diamond),
	OT_TEST_CASE(test_north_faces_up_right_and_east_down_right_along_tile_edges),
	OT_TEST_CASE(test_the_camera_looks_north_west_from_30_degrees_up_at_north),
	OT_TEST_CASE(test_direction_d_plus_8_is_d_turned_a_quarter_clockwise),
	OT_TEST_CASE(test_unproject_inverts_project),
	OT_TEST_CASE(test_sample_rays_run_through_their_pixel_from_the_camera_side),
	OT_TEST_CASE(test_bounds_over_every_direction_span_the_art_direction_scale),
	OT_TEST_CASE(test_point_offsets_round_half_away_from_zero),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
