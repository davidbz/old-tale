#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/ot_err.h"
#include "platform/args.h"
#include "platform/clock.h"
#include "platform/input.h"
#include "sim/sim.h"

enum {
	WINDOW_WIDTH = 1280,
	WINDOW_HEIGHT = 720,
	EXIT_USAGE = 2,
	MATCH_SEED = 1,
	MATCH_PLAYERS = 2,
	PATH_SIZE = 4096,
	ERROR_SIZE = 256,
	BACKGROUND_RED = 0x26,
	BACKGROUND_GREEN = 0x28,
	BACKGROUND_BLUE = 0x2a,
	BACKGROUND_ALPHA = 0xff,
};

typedef enum match_file {
	TERRAIN_FILE,
	UNITS_FILE,
	MAP_FILE,
	MATCH_FILES,
} match_file;

/* The parsed tables keep views into text, so text lives as long as they do. */
typedef struct match {
	char *text[MATCH_FILES];
	sim_terrain terrain;
	sim_units units;
	sim_map map;
	sim_state state;
} match;

typedef struct frame_loop {
	plat_input_source source;
	SDL_Renderer *renderer;
	sim_state *sim;
	uint32_t max_frames;
} frame_loop;

typedef struct window_events {
	bool quit;
	bool exposed;
} window_events;

static OT_MUST_USE ot_err join_path(const char *dir, const char *name, const char *suffix, char *out)
{
	const int len = snprintf(out, PATH_SIZE, "%s/%s%s", dir, name, suffix);
	if (len < 0 || len >= PATH_SIZE) {
		(void)SDL_SetError("the path to %s is longer than %d bytes", name, PATH_SIZE - 1);
		return OT_ERR_ARGS;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_text(const char *path, char **text, int32_t *len)
{
	size_t size = 0;
	*text = SDL_LoadFile(path, &size);
	if (*text == NULL) {
		return OT_ERR_FILE_READ;
	}
	if (size > INT32_MAX) {
		(void)SDL_SetError("%s: longer than %d bytes", path, (int)INT32_MAX);
		return OT_ERR_FILE_READ;
	}
	*len = (int32_t)size;
	return OT_OK;
}

static OT_MUST_USE ot_err parse_match_text(match *m, match_file file, int32_t len, int32_t *line)
{
	switch (file) {
	case TERRAIN_FILE:
		return sim_terrain_parse(m->text[file], len, &m->terrain, line);
	case UNITS_FILE:
		return sim_units_parse(m->text[file], len, &m->units, line);
	case MAP_FILE:
		return sim_map_parse(m->text[file], len, &m->terrain, &m->map, line);
	case MATCH_FILES:
		break;
	}
	assert(false);
	return OT_ERR_FILE_READ;
}

static OT_MUST_USE ot_err parse_match_file(match *m, match_file file, const char *path, int32_t len)
{
	int32_t line = 0;
	const ot_err err = parse_match_text(m, file, len, &line);
	if (err != OT_OK) {
		(void)SDL_SetError("%s:%d", path, (int)line);
	}
	return err;
}

static OT_MUST_USE ot_err expect_folder(const char *path)
{
	SDL_PathInfo info;
	if (!SDL_GetPathInfo(path, &info)) {
		char reason[ERROR_SIZE];
		(void)SDL_strlcpy(reason, SDL_GetError(), sizeof reason);
		(void)SDL_SetError("%s: %s", path, reason);
		return OT_ERR_FILE_READ;
	}
	if (info.type != SDL_PATHTYPE_DIRECTORY) {
		(void)SDL_SetError("%s: not a folder", path);
		return OT_ERR_FILE_READ;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err load_match_file(match *m, match_file file, const char *data, const char *name)
{
	char path[PATH_SIZE];
	ot_err err = join_path(data, name, "", path);
	if (err != OT_OK) {
		return err;
	}
	int32_t len = 0;
	err = load_text(path, &m->text[file], &len);
	if (err != OT_OK) {
		return err;
	}
	return parse_match_file(m, file, path, len);
}

/* The map needs the terrain, so the files load in the order of match_file. */
static OT_MUST_USE ot_err load_match(const plat_args *args, match *m)
{
	ot_err err = expect_folder(args->assets);
	if (err != OT_OK) {
		return err;
	}
	char map_name[PATH_SIZE];
	err = join_path("maps", args->map, ".map", map_name);
	if (err != OT_OK) {
		return err;
	}
	const char *const names[MATCH_FILES] = { "terrain.tbl", "units.tbl", map_name };
	for (int32_t file = 0; file < MATCH_FILES; file++) {
		err = load_match_file(m, (match_file)file, args->data, names[file]);
		if (err != OT_OK) {
			return err;
		}
	}
	const sim_match settings = {
		.seed = MATCH_SEED,
		.player_count = MATCH_PLAYERS,
		.cheats = true,
		.map = &m->map,
		.terrain = &m->terrain,
		.units = &m->units,
	};
	sim_init(&m->state, &settings);
	return OT_OK;
}

static void free_match(match *m)
{
	for (int32_t file = 0; file < MATCH_FILES; file++) {
		SDL_free(m->text[file]);
		m->text[file] = NULL;
	}
}

static window_events scan_events(const plat_frame *frame)
{
	window_events events = { .quit = false, .exposed = false };
	for (uint32_t i = 0; i < frame->event_count; i++) {
		if (frame->events[i].kind == PLAT_EVENT_QUIT) {
			events.quit = true;
		}
		if (frame->events[i].kind == PLAT_EVENT_EXPOSED) {
			events.exposed = true;
		}
	}
	return events;
}

static void step_sim(sim_state *sim, uint32_t steps)
{
	static const sim_command_list k_no_commands = { .count = 0 };
	for (uint32_t i = 0; i < steps; i++) {
		sim_step(sim, &k_no_commands);
	}
}

static OT_MUST_USE ot_err draw_frame(SDL_Renderer *renderer)
{
	if (!SDL_SetRenderDrawColor(renderer, BACKGROUND_RED, BACKGROUND_GREEN, BACKGROUND_BLUE, BACKGROUND_ALPHA)) {
		return OT_ERR_PLATFORM;
	}
	if (!SDL_RenderClear(renderer)) {
		return OT_ERR_PLATFORM;
	}
	if (!SDL_RenderPresent(renderer)) {
		return OT_ERR_PLATFORM;
	}
	return OT_OK;
}

/* A bounded run fails without an expose event, so the CI window check needs a real window. */
static OT_MUST_USE ot_err run_frames(const frame_loop *loop)
{
	plat_frame frame;
	uint32_t alpha = 0;
	bool exposed = false;
	for (uint32_t count = 0; loop->max_frames == PLAT_RUN_UNTIL_QUIT || count < loop->max_frames; count++) {
		ot_err err = loop->source.next_frame(loop->source.context, &frame);
		if (err != OT_OK) {
			return err;
		}
		const window_events events = scan_events(&frame);
		if (events.exposed) {
			exposed = true;
		}
		if (events.quit) {
			return OT_OK;
		}
		const plat_frame_time time = plat_frame_time_advance(alpha, frame.units);
		alpha = time.alpha;
		if (loop->sim != NULL) {
			step_sim(loop->sim, time.steps);
		}
		err = draw_frame(loop->renderer);
		if (err != OT_OK) {
			return err;
		}
	}
	if (!exposed) {
		(void)SDL_SetError("the window was not exposed within %u frames", (unsigned)loop->max_frames);
		return OT_ERR_PLATFORM;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err run_window(const plat_args *args, sim_state *sim)
{
	SDL_Window *window = NULL;
	SDL_Renderer *renderer = NULL;
	ot_err err = OT_OK;
	if (!SDL_CreateWindowAndRenderer("Old Tale", WINDOW_WIDTH, WINDOW_HEIGHT, 0, &window, &renderer)) {
		err = OT_ERR_PLATFORM;
		goto cleanup;
	}
	const char *renderer_name = SDL_GetRendererName(renderer);
	if (renderer_name == NULL) {
		err = OT_ERR_PLATFORM;
		goto cleanup;
	}
	(void)printf("old-tale-sandbox: video=%s renderer=%s\n", SDL_GetCurrentVideoDriver(), renderer_name);
	plat_sdl_source sdl_source;
	const frame_loop loop = {
		.source = plat_sdl_source_start(&sdl_source),
		.renderer = renderer,
		.sim = sim,
		.max_frames = args->max_frames,
	};
	err = run_frames(&loop);
	if (err == OT_OK && sim != NULL) {
		(void)printf("old-tale-sandbox: map=%s ticks=%u\n", args->map, (unsigned)sim_tick(sim));
	}

cleanup:
	if (renderer != NULL) {
		SDL_DestroyRenderer(renderer);
	}
	if (window != NULL) {
		SDL_DestroyWindow(window);
	}
	return err;
}

static OT_MUST_USE ot_err run(const plat_args *args, match *m)
{
	sim_state *sim = NULL;
	if (args->map != NULL) {
		const ot_err err = load_match(args, m);
		if (err != OT_OK) {
			return err;
		}
		sim = &m->state;
	}
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		return OT_ERR_PLATFORM;
	}
	return run_window(args, sim);
}

int main(int argc, char *argv[])
{
	plat_args args;
	const ot_err args_err = plat_args_parse(argc, (const char *const *)argv, &args);
	if (args_err != OT_OK) {
		(void)fprintf(stderr,
			"old-tale-sandbox: %s\nusage: old-tale-sandbox [--max-frames N] [--map NAME --assets DIR --data DIR]\n",
			ot_err_str(args_err));
		return EXIT_USAGE;
	}
	static match s_match;
	const ot_err err = run(&args, &s_match);
	/* SDL_Quit() clears SDL_GetError(). */
	if (err != OT_OK) {
		(void)fprintf(stderr, "old-tale-sandbox: %s: %s\n", ot_err_str(err), SDL_GetError());
	}
	SDL_Quit();
	free_match(&s_match);
	return err == OT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
