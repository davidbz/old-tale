#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keycode.h>

#include <stdbool.h>

#include "core/ot_err.h"
#include "ot_test.h"
#include "platform/input.h"

static bool push_key_down(bool repeat)
{
	SDL_Event event = { 0 };
	event.key.type = SDL_EVENT_KEY_DOWN;
	event.key.key = SDLK_A;
	event.key.down = true;
	event.key.repeat = repeat;
	return SDL_PushEvent(&event);
}

static bool hold_a_key(plat_frame *out)
{
	plat_sdl_source sdl;
	const plat_input_source source = plat_sdl_source_start(&sdl);
	if (!push_key_down(false) || !push_key_down(true) || !push_key_down(true)) {
		return false;
	}
	return source.next_frame(source.context, out) == OT_OK;
}

static int test_a_held_key_gives_one_key_down(void)
{
	static plat_frame frame;
	OT_EXPECT(hold_a_key(&frame));
	OT_EXPECT_EQ_I64(frame.event_count, 1);
	OT_EXPECT_EQ_I64(frame.events[0].kind, PLAT_EVENT_KEY_DOWN);
	OT_EXPECT_EQ_I64(frame.events[0].key, SDLK_A);
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_a_held_key_gives_one_key_down),
};

int main(void)
{
	if (!SDL_Init(SDL_INIT_EVENTS)) {
		return 1;
	}
	const int failed = ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
	SDL_Quit();
	return failed;
}
