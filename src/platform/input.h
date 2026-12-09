#ifndef PLAT_INPUT_H
#define PLAT_INPUT_H

#include <stdint.h>

#include "core/ot_err.h"

enum { PLAT_FRAME_MAX_EVENTS = 256 };

typedef enum plat_event_kind {
	PLAT_EVENT_QUIT,
	PLAT_EVENT_EXPOSED,
	PLAT_EVENT_KEY_DOWN,
	PLAT_EVENT_MOUSE_MOVE,
	PLAT_EVENT_MOUSE_DOWN,
	PLAT_EVENT_MOUSE_UP,
} plat_event_kind;

/* x and y are window pixels, for the mouse events. key is an SDL keycode. clicks counts a double click as 2. */
typedef struct plat_event {
	uint8_t kind;
	uint8_t button;
	uint8_t clicks;
	uint32_t key;
	int32_t x;
	int32_t y;
} plat_event;

/* One frame's input and its time step, in units of 1/1200 s. */
typedef struct plat_frame {
	uint64_t units;
	uint32_t event_count;
	plat_event events[PLAT_FRAME_MAX_EVENTS];
} plat_frame;

/* The frame loop reads its input and its time only through a source, so it can't tell SDL from a script. */
typedef struct plat_input_source {
	void *context;
	OT_MUST_USE ot_err (*next_frame)(void *context, plat_frame *out);
} plat_input_source;

typedef struct plat_sdl_source {
	uint64_t last_ns;
	uint32_t carry;
} plat_sdl_source;

/* SDL's events and the time measured since the last frame. SDL must be initialized. */
plat_input_source plat_sdl_source_start(plat_sdl_source *source);

#endif
