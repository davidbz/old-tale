#include <SDL3/SDL_error.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/ot_err.h"
#include "platform/args.h"
#include "platform/clock.h"
#include "platform/input.h"

enum {
	WINDOW_WIDTH = 1280,
	WINDOW_HEIGHT = 720,
	EXIT_USAGE = 2,
	BACKGROUND_RED = 0x26,
	BACKGROUND_GREEN = 0x28,
	BACKGROUND_BLUE = 0x2a,
	BACKGROUND_ALPHA = 0xff,
};

typedef struct frame_loop {
	plat_input_source source;
	SDL_Renderer *renderer;
	uint32_t max_frames;
} frame_loop;

typedef struct window_events {
	bool quit;
	bool exposed;
} window_events;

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
		alpha = plat_frame_time_advance(alpha, frame.units).alpha;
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

static OT_MUST_USE ot_err run_window(const plat_args *args)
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
		.max_frames = args->max_frames,
	};
	err = run_frames(&loop);

cleanup:
	if (renderer != NULL) {
		SDL_DestroyRenderer(renderer);
	}
	if (window != NULL) {
		SDL_DestroyWindow(window);
	}
	return err;
}

int main(int argc, char *argv[])
{
	plat_args args;
	const ot_err args_err = plat_args_parse(argc, (const char *const *)argv, &args);
	if (args_err != OT_OK) {
		(void)fprintf(stderr, "old-tale-sandbox: %s\nusage: old-tale-sandbox [--max-frames N]\n", ot_err_str(args_err));
		return EXIT_USAGE;
	}
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		(void)fprintf(stderr, "old-tale-sandbox: %s: %s\n", ot_err_str(OT_ERR_PLATFORM), SDL_GetError());
		return EXIT_FAILURE;
	}
	const ot_err err = run_window(&args);
	/* SDL_Quit() clears SDL_GetError(). */
	if (err != OT_OK) {
		(void)fprintf(stderr, "old-tale-sandbox: %s: %s\n", ot_err_str(err), SDL_GetError());
	}
	SDL_Quit();
	return err == OT_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
