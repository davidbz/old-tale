#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>

#include <stdbool.h>
#include <stdint.h>

#include "core/ot_err.h"
#include "platform/clock.h"
#include "platform/input.h"

enum { FRAME_DELAY_MS = 16 };

static bool event_from_sdl(const SDL_Event *sdl, plat_event *out)
{
	switch (sdl->type) {
	case SDL_EVENT_QUIT:
		*out = (plat_event){ .kind = PLAT_EVENT_QUIT };
		return true;
	case SDL_EVENT_WINDOW_EXPOSED:
		*out = (plat_event){ .kind = PLAT_EVENT_EXPOSED };
		return true;
	case SDL_EVENT_KEY_DOWN:
		if (sdl->key.repeat) {
			return false;
		}
		*out = (plat_event){ .kind = PLAT_EVENT_KEY_DOWN, .key = sdl->key.key };
		return true;
	case SDL_EVENT_MOUSE_MOTION:
		*out = (plat_event){ .kind = PLAT_EVENT_MOUSE_MOVE, .x = (int32_t)sdl->motion.x, .y = (int32_t)sdl->motion.y };
		return true;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		*out = (plat_event){
			.kind = sdl->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? PLAT_EVENT_MOUSE_DOWN : PLAT_EVENT_MOUSE_UP,
			.button = sdl->button.button,
			.clicks = sdl->button.clicks,
			.x = (int32_t)sdl->button.x,
			.y = (int32_t)sdl->button.y,
		};
		return true;
	default:
		return false;
	}
}

/* A full frame leaves the rest of SDL's queue for the next frame, so no event is lost. */
static OT_MUST_USE ot_err next_sdl_frame(void *context, plat_frame *out)
{
	plat_sdl_source *source = context;
	SDL_Delay(FRAME_DELAY_MS);
	out->event_count = 0;
	SDL_Event event;
	while (out->event_count < PLAT_FRAME_MAX_EVENTS && SDL_PollEvent(&event)) {
		if (event_from_sdl(&event, &out->events[out->event_count])) {
			out->event_count++;
		}
	}
	const uint64_t now_ns = SDL_GetTicksNS();
	out->units = plat_units_from_ns(now_ns - source->last_ns, &source->carry);
	source->last_ns = now_ns;
	return OT_OK;
}

plat_input_source plat_sdl_source_start(plat_sdl_source *source)
{
	*source = (plat_sdl_source){ .last_ns = SDL_GetTicksNS(), .carry = 0 };
	return (plat_input_source){ .context = source, .next_frame = next_sdl_frame };
}
