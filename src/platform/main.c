/*
 * main.c: entry point of old-tale-sandbox. Opens an empty window and runs
 * until the window is closed, or for --max-frames frames.
 *
 * Errors are returned up to main(), which logs them once and exits non-zero
 * (docs/BRIEF.md §9.2).
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "core/ot_err.h"
#include "platform/args.h"

enum {
	WINDOW_WIDTH = 1280,
	WINDOW_HEIGHT = 720,
	FRAME_DELAY_MS = 16,
};

/* Drains the event queue. Returns true when the user asked to quit. */
static bool quit_requested(void)
{
	bool quit = false;
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		if (event.type == SDL_EVENT_QUIT) {
			quit = true;
		}
	}
	return quit;
}

static OT_MUST_USE ot_err draw_frame(SDL_Renderer *renderer)
{
	if (!SDL_SetRenderDrawColor(renderer, 0x26, 0x28, 0x2a, 0xff)) {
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

static OT_MUST_USE ot_err run_frames(SDL_Renderer *renderer, uint32_t max_frames)
{
	for (uint32_t frame = 0; max_frames == 0 || frame < max_frames; frame++) {
		if (quit_requested()) {
			return OT_OK;
		}
		const ot_err err = draw_frame(renderer);
		if (err != OT_OK) {
			return err;
		}
		SDL_Delay(FRAME_DELAY_MS);
	}
	return OT_OK;
}

/* Runs the window until quit or max_frames. SDL must be initialized. */
static OT_MUST_USE ot_err run_window(const plat_args *args)
{
	SDL_Window *window = NULL;
	SDL_Renderer *renderer = NULL;
	ot_err err = OT_OK;
	if (!SDL_CreateWindowAndRenderer("Old Tale", WINDOW_WIDTH, WINDOW_HEIGHT, 0, &window, &renderer)) {
		err = OT_ERR_PLATFORM;
		goto cleanup;
	}
	err = run_frames(renderer, args->max_frames);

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
		return 2;
	}
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		(void)fprintf(stderr, "old-tale-sandbox: %s: %s\n", ot_err_str(OT_ERR_PLATFORM), SDL_GetError());
		return 1;
	}
	const ot_err err = run_window(&args);
	/* SDL_Quit() clears SDL_GetError(), so the error is printed first. */
	if (err != OT_OK) {
		(void)fprintf(stderr, "old-tale-sandbox: %s: %s\n", ot_err_str(err), SDL_GetError());
	}
	SDL_Quit();
	return err == OT_OK ? 0 : 1;
}
