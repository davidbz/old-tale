#include <assert.h>
#include <math.h>
#include <stdint.h>

#include "spritetracer/tracer.h"

enum {
	AXIS_X,
	AXIS_Y,
	AXIS_Z,
};

enum {
	STEP_0,
	STEP_11_25,
	STEP_22_5,
	STEP_33_75,
	STEP_45,
	STEP_56_25,
	STEP_67_5,
	STEP_78_75,
	STEP_90,
	QUARTER_STEPS,
};

/* A meter north runs up and right along a tile edge, and a meter east down and
 * right along the other. The camera is orthographic, so both screen axes show
 * a meter at one length, 8√2 px, and a meter up gets what the ground leaves of
 * it on the down axis: √(128 - 32) = 4√6 px. */
enum {
	HALF_TURN = 2 * STEP_90,
	THREE_QUARTER_TURN = 3 * STEP_90,
	TILE_WIDTH_PX = 64,
	TILE_HEIGHT_PX = 32,
	TILE_SIDE_M = 4,
	NORTH_RIGHT_PX = TILE_WIDTH_PX / 2 / TILE_SIDE_M,
	NORTH_UP_PX = TILE_HEIGHT_PX / 2 / TILE_SIDE_M,
	PX_PER_M_SQUARED = 2 * NORTH_RIGHT_PX * NORTH_RIGHT_PX,
	HEIGHT_PX_SQUARED = PX_PER_M_SQUARED - (2 * NORTH_UP_PX * NORTH_UP_PX),
};

_Static_assert(HALF_TURN + HALF_TURN == TRACER_DIRECTIONS, "the quarter steps span a quarter of the directions");

static const double k_half = 0.5;
static const double k_north_right_px = NORTH_RIGHT_PX;
static const double k_north_up_px = NORTH_UP_PX;
static const double k_px_per_m_squared = PX_PER_M_SQUARED;
static const double k_samples_per_side = TRACER_SAMPLES_PER_SIDE;
static const double k_int64_limit = 0x1p63;

static double dot(tracer_vec3 a, tracer_vec3 b)
{
	double sum = 0.0;
	for (int32_t i = 0; i < TRACER_AXES; i++) {
		sum += a.xyz[i] * b.xyz[i];
	}
	return sum;
}

static tracer_vec3 cross(tracer_vec3 a, tracer_vec3 b)
{
	tracer_vec3 out;
	out.xyz[AXIS_X] = (a.xyz[AXIS_Y] * b.xyz[AXIS_Z]) - (a.xyz[AXIS_Z] * b.xyz[AXIS_Y]);
	out.xyz[AXIS_Y] = (a.xyz[AXIS_Z] * b.xyz[AXIS_X]) - (a.xyz[AXIS_X] * b.xyz[AXIS_Z]);
	out.xyz[AXIS_Z] = (a.xyz[AXIS_X] * b.xyz[AXIS_Y]) - (a.xyz[AXIS_Y] * b.xyz[AXIS_X]);
	return out;
}

static double half_angle_cosine(double whole_cosine)
{
	return sqrt((1.0 + whole_cosine) * k_half);
}

/* sin(a / 2) = sin a / (2 cos(a / 2)) gives the correctly rounded sines, where
 * sqrt((1 - cos a) / 2) loses bits to cancellation. */
static void halve(double cosines[QUARTER_STEPS], int32_t whole, int32_t half)
{
	cosines[half] = half_angle_cosine(cosines[whole]);
	cosines[STEP_90 - half] = k_half * cosines[STEP_90 - whole] / cosines[half];
}

static void quarter_cosines(double cosines[QUARTER_STEPS])
{
	cosines[STEP_0] = 1.0;
	cosines[STEP_90] = 0.0;
	cosines[STEP_45] = half_angle_cosine(cosines[STEP_90]);
	halve(cosines, STEP_45, STEP_22_5);
	halve(cosines, STEP_22_5, STEP_11_25);
	halve(cosines, STEP_67_5, STEP_33_75);
}

static double direction_cosine(const double quarter[QUARTER_STEPS], int32_t direction)
{
	const int32_t from_north = direction <= HALF_TURN ? direction : TRACER_DIRECTIONS - direction;
	if (from_north <= STEP_90) {
		return quarter[from_north];
	}
	return -quarter[HALF_TURN - from_north];
}

/* The model turns clockwise, so in model space the map turns counter-clockwise. */
static tracer_camera camera_for(tracer_turn turn, double height_px)
{
	const tracer_vec3 north = { { turn.cosine, turn.sine, 0.0 } };
	const tracer_vec3 east = { { turn.sine, -turn.cosine, 0.0 } };
	tracer_camera camera = { .turn = turn };
	for (int32_t axis = AXIS_X; axis < AXIS_Z; axis++) {
		camera.right.xyz[axis] = k_north_right_px * (north.xyz[axis] + east.xyz[axis]);
		camera.down.xyz[axis] = k_north_up_px * (east.xyz[axis] - north.xyz[axis]);
	}
	camera.down.xyz[AXIS_Z] = -height_px;
	const tracer_vec3 into_screen = cross(camera.right, camera.down);
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		camera.view.xyz[axis] = into_screen.xyz[axis] / k_px_per_m_squared;
	}
	return camera;
}

void tracer_turns_init(tracer_turn out[TRACER_DIRECTIONS])
{
	double cosines[QUARTER_STEPS];
	quarter_cosines(cosines);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		const int32_t quarter_turn_back = (d + THREE_QUARTER_TURN) % TRACER_DIRECTIONS;
		out[d] = (tracer_turn){
			.cosine = direction_cosine(cosines, d),
			.sine = direction_cosine(cosines, quarter_turn_back),
		};
	}
}

void tracer_cameras_init(tracer_camera out[TRACER_DIRECTIONS])
{
	tracer_turn turns[TRACER_DIRECTIONS];
	tracer_turns_init(turns);
	const double height_px = sqrt(HEIGHT_PX_SQUARED);
	for (int32_t d = 0; d < TRACER_DIRECTIONS; d++) {
		out[d] = camera_for(turns[d], height_px);
	}
}

tracer_vec2 tracer_project(const tracer_camera *camera, tracer_vec3 point)
{
	return (tracer_vec2){ .x = dot(camera->right, point), .y = dot(camera->down, point) };
}

tracer_vec3 tracer_unproject(const tracer_camera *camera, tracer_vec2 screen, double depth)
{
	tracer_vec3 point;
	for (int32_t axis = 0; axis < TRACER_AXES; axis++) {
		const double on_screen = (screen.x * camera->right.xyz[axis]) + (screen.y * camera->down.xyz[axis]);
		point.xyz[axis] = (on_screen / k_px_per_m_squared) + (depth * camera->view.xyz[axis]);
	}
	return point;
}

static double sample_center(int32_t index)
{
	return ((double)index + k_half) / k_samples_per_side;
}

tracer_ray tracer_sample_ray(const tracer_camera *camera, double start_depth, int32_t x, int32_t y, int32_t sample)
{
	assert(sample >= 0 && sample < TRACER_SAMPLES);
	const tracer_vec2 screen = {
		.x = (double)x + sample_center(sample % TRACER_SAMPLES_PER_SIDE),
		.y = (double)y + sample_center(sample / TRACER_SAMPLES_PER_SIDE),
	};
	return (tracer_ray){ .origin = tracer_unproject(camera, screen, start_depth), .dir = camera->view };
}

static double lesser(double a, double b)
{
	return a < b ? a : b;
}

static double greater(double a, double b)
{
	return a > b ? a : b;
}

tracer_screen_box tracer_bounds(
	const tracer_camera cameras[TRACER_DIRECTIONS], int32_t directions, const tracer_vec3 *points, int32_t count)
{
	assert(count > 0 && directions > 0 && directions <= TRACER_DIRECTIONS);
	const tracer_vec2 first = tracer_project(&cameras[0], points[0]);
	tracer_screen_box box = { .min = first, .max = first };
	for (int32_t d = 0; d < directions; d++) {
		for (int32_t i = 0; i < count; i++) {
			const tracer_vec2 at = tracer_project(&cameras[d], points[i]);
			box.min = (tracer_vec2){ .x = lesser(box.min.x, at.x), .y = lesser(box.min.y, at.y) };
			box.max = (tracer_vec2){ .x = greater(box.max.x, at.x), .y = greater(box.max.y, at.y) };
		}
	}
	return box;
}

static int64_t whole_pixels(double px)
{
	const double magnitude = px < 0.0 ? -px : px;
	double whole = floor(magnitude);
	if (magnitude - whole >= k_half) {
		whole += 1.0;
	}
	assert(whole < k_int64_limit);
	return px < 0.0 ? -(int64_t)whole : (int64_t)whole;
}

tracer_pixel_offset tracer_point_offset(const tracer_camera *camera, tracer_vec3 point)
{
	const tracer_vec2 at = tracer_project(camera, point);
	return (tracer_pixel_offset){ .x = whole_pixels(at.x), .y = whole_pixels(at.y) };
}
