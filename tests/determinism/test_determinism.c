#include <SDL3/SDL_error.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "ot_test.h"
#include "sim/sim.h"

enum {
	PATH_SIZE = 1024,
	TBL_SECTIONS = 256,
	TBL_FIELDS = 4096,
	STREAM_TICKS = 256,
	STREAM_COMMANDS = 1024,
	REPLAY_TICKS = 400,
	HASH_LINE_SIZE = 32,
	HASHES_SIZE = (REPLAY_TICKS + 1) * HASH_LINE_SIZE,
	DESTROY_TICK = 80,
	DESTROYED_INDEX = 1,
	DESTROYED_GENERATION = 1,
	FLAG_ARG = 1,
	DIR_ARG = 2,
	WRITE_ARGC = 3,
	USAGE_EXIT = 2,
};

#define GOLDEN_NAME "pond_skirmish.hash"

typedef enum fixture_file {
	TERRAIN_FILE,
	UNITS_FILE,
	MAP_FILE,
	STREAM_FILE,
	FIXTURE_FILES,
} fixture_file;

static const char *const k_fixture_paths[FIXTURE_FILES] = {
	[TERRAIN_FILE] = OT_DETERMINISM_DIR "/terrain.tbl",
	[UNITS_FILE] = OT_DETERMINISM_DIR "/units.tbl",
	[MAP_FILE] = OT_DETERMINISM_DIR "/pond.map",
	[STREAM_FILE] = OT_DETERMINISM_DIR "/pond_skirmish.cmds",
};
static const char k_map_name[] = "pond";
static const char k_golden_path[] = OT_DETERMINISM_GOLDEN_DIR "/" GOLDEN_NAME;
static const char k_write_flag[] = "--write";

typedef struct fixture {
	char *text[FIXTURE_FILES];
	int32_t len[FIXTURE_FILES];
	sim_terrain terrain;
	sim_units units;
	sim_map map;
	core_tbl_section sections[TBL_SECTIONS];
	core_tbl_field fields[TBL_FIELDS];
	sim_stream_tick ticks[STREAM_TICKS];
	sim_command commands[STREAM_COMMANDS];
	sim_stream stream;
} fixture;

/* One line per tick from 0 to REPLAY_TICKS: the tick, then the state's hash in hex. */
typedef struct hash_text {
	char bytes[HASHES_SIZE];
	int32_t len;
} hash_text;

static int load(const char *path, char **text, int32_t *len)
{
	size_t size = 0;
	*text = SDL_LoadFile(path, &size);
	if (*text == NULL) {
		(void)fprintf(stderr, "%s: %s\n", path, SDL_GetError());
		return 1;
	}
	if (size > INT32_MAX) {
		(void)fprintf(stderr, "%s: longer than %d bytes\n", path, (int)INT32_MAX);
		return 1;
	}
	*len = (int32_t)size;
	return 0;
}

static int expect_parsed(ot_err err, fixture_file file, int32_t line)
{
	if (err != OT_OK) {
		(void)fprintf(stderr, "%s:%d: %s\n", k_fixture_paths[file], (int)line, ot_err_str(err));
		return 1;
	}
	return 0;
}

static int parse_stream(fixture *f)
{
	core_tbl tbl = {
		.sections = f->sections,
		.section_capacity = TBL_SECTIONS,
		.fields = f->fields,
		.field_capacity = TBL_FIELDS,
	};
	f->stream = (sim_stream){
		.ticks = f->ticks,
		.tick_capacity = STREAM_TICKS,
		.commands = f->commands,
		.command_capacity = STREAM_COMMANDS,
	};
	int32_t line = 0;
	const ot_err err = sim_stream_parse(
		f->text[STREAM_FILE], f->len[STREAM_FILE], &f->map, &f->terrain, &f->units, &tbl, &f->stream, &line);
	if (err == OT_ERR_SIM_STREAM_TABLES) {
		(void)fprintf(stderr, "the fixture tables hash to %016" PRIx64 "\n", sim_tables_hash(&f->terrain, &f->units));
	}
	OT_EXPECT_EQ_I64(expect_parsed(err, STREAM_FILE, line), 0);
	OT_EXPECT(core_str_eq(f->stream.header.map, k_map_name));
	OT_EXPECT(f->stream.tick_count > 0 && f->stream.ticks[f->stream.tick_count - 1].tick < REPLAY_TICKS);
	return 0;
}

static int load_fixture(fixture *f)
{
	for (int32_t i = 0; i < FIXTURE_FILES; i++) {
		OT_EXPECT_EQ_I64(load(k_fixture_paths[i], &f->text[i], &f->len[i]), 0);
	}
	int32_t line = 0;
	ot_err err = sim_terrain_parse(f->text[TERRAIN_FILE], f->len[TERRAIN_FILE], &f->terrain, &line);
	OT_EXPECT_EQ_I64(expect_parsed(err, TERRAIN_FILE, line), 0);
	err = sim_units_parse(f->text[UNITS_FILE], f->len[UNITS_FILE], &f->units, &line);
	OT_EXPECT_EQ_I64(expect_parsed(err, UNITS_FILE, line), 0);
	err = sim_map_parse(f->text[MAP_FILE], f->len[MAP_FILE], &f->terrain, &f->map, &line);
	OT_EXPECT_EQ_I64(expect_parsed(err, MAP_FILE, line), 0);
	return parse_stream(f);
}

static void free_fixture(fixture *f)
{
	for (int32_t i = 0; i < FIXTURE_FILES; i++) {
		SDL_free(f->text[i]);
		f->text[i] = NULL;
	}
}

static int with_fixture(int (*check)(const fixture *f))
{
	static fixture f;
	int result = load_fixture(&f);
	if (result == 0) {
		result = check(&f);
	}
	free_fixture(&f);
	return result;
}

static void append_hash(hash_text *out, uint32_t tick, uint64_t hash)
{
	const int written =
		snprintf(out->bytes + out->len, (size_t)(HASHES_SIZE - out->len), "%" PRIu32 " %016" PRIx64 "\n", tick, hash);
	assert(written > 0 && written < HASHES_SIZE - out->len);
	out->len += written;
}

static void start_match(sim_state *state, const fixture *f)
{
	const sim_stream_header *h = &f->stream.header;
	const sim_match match = {
		.seed = h->seed,
		.player_count = h->player_count,
		.cheats = h->cheats,
		.map = &f->map,
		.terrain = &f->terrain,
		.units = &f->units,
	};
	sim_init(state, &match);
}

static void step_tick(sim_state *state, const sim_stream *stream, int32_t *next)
{
	static sim_command_list list;
	list.count = 0;
	if (*next < stream->tick_count && stream->ticks[*next].tick == sim_tick(state)) {
		const sim_stream_tick *tick = &stream->ticks[*next];
		list.count = tick->count;
		memcpy(list.commands, &stream->commands[tick->first], tick->count * sizeof list.commands[0]);
		(*next)++;
	}
	sim_step(state, &list);
}

static void replay(const fixture *f, hash_text *out)
{
	static sim_state state;
	start_match(&state, f);
	out->len = 0;
	append_hash(out, sim_tick(&state), sim_hash(&state));
	int32_t next = 0;
	while (sim_tick(&state) < REPLAY_TICKS) {
		step_tick(&state, &f->stream, &next);
		append_hash(out, sim_tick(&state), sim_hash(&state));
	}
}

static core_str line_at(core_str text, int32_t *start)
{
	const core_str rest = core_str_slice(text, *start, text.len);
	const int32_t newline = core_str_find(rest, '\n');
	const int32_t end = newline < 0 ? rest.len : newline;
	*start += newline < 0 ? rest.len : newline + 1;
	return core_str_slice(rest, 0, end);
}

static int compare_hashes(const char *expected_name, core_str expected, const char *actual_name, core_str actual)
{
	int32_t expected_at = 0;
	int32_t actual_at = 0;
	for (int32_t tick = 0; expected_at < expected.len || actual_at < actual.len; tick++) {
		const core_str want = line_at(expected, &expected_at);
		const core_str got = line_at(actual, &actual_at);
		if (!core_str_same(want, got)) {
			(void)fprintf(stderr, "first difference at tick %d: %s \"%.*s\", %s \"%.*s\"\n", (int)tick, expected_name,
				(int)want.len, want.ptr, actual_name, (int)got.len, got.ptr);
			return 1;
		}
	}
	return 0;
}

static core_str text_of(const hash_text *t)
{
	return (core_str){ t->bytes, t->len };
}

static int replays_to_the_golden(const fixture *f)
{
	static hash_text replayed;
	char *golden = NULL;
	int32_t golden_len = 0;
	int result = load(k_golden_path, &golden, &golden_len);
	if (result == 0) {
		replay(f, &replayed);
		result = compare_hashes("golden", (core_str){ golden, golden_len }, "replay", text_of(&replayed));
	}
	SDL_free(golden);
	return result;
}

static int replays_twice_alike(const fixture *f)
{
	static hash_text first;
	static hash_text second;
	replay(f, &first);
	replay(f, &second);
	return compare_hashes("first replay", text_of(&first), "second replay", text_of(&second));
}

static int destroys_a_moving_unit(const fixture *f)
{
	static sim_state state;
	const sim_entity unit = sim_entity_make(DESTROYED_INDEX, DESTROYED_GENERATION);
	start_match(&state, f);
	int32_t next = 0;
	while (sim_tick(&state) < DESTROY_TICK) {
		step_tick(&state, &f->stream, &next);
	}
	OT_EXPECT(sim_entity_alive(&state, unit));
	OT_EXPECT_EQ_I64(sim_entity_move_state(&state, unit), SIM_MOVE_MOVING);
	step_tick(&state, &f->stream, &next);
	OT_EXPECT(!sim_entity_alive(&state, unit));
	return 0;
}

static int test_the_stream_replays_to_the_golden_hashes(void)
{
	return with_fixture(replays_to_the_golden);
}

static int test_two_replays_in_one_process_agree_on_every_tick(void)
{
	return with_fixture(replays_twice_alike);
}

static int test_the_stream_destroys_a_unit_while_it_moves(void)
{
	return with_fixture(destroys_a_moving_unit);
}

static int save_golden(const fixture *f, const char *path)
{
	static hash_text replayed;
	replay(f, &replayed);
	if (!SDL_SaveFile(path, replayed.bytes, (size_t)replayed.len)) {
		(void)fprintf(stderr, "%s: %s\n", path, SDL_GetError());
		return 1;
	}
	return 0;
}

static int write_golden(const char *dir)
{
	static fixture f;
	char path[PATH_SIZE];
	const int written = snprintf(path, sizeof path, "%s/" GOLDEN_NAME, dir);
	if (written < 0 || written >= PATH_SIZE) {
		(void)fprintf(stderr, "%s: the golden's path is longer than %d bytes\n", dir, PATH_SIZE - 1);
		return 1;
	}
	int result = load_fixture(&f);
	if (result == 0) {
		result = save_golden(&f, path);
	}
	free_fixture(&f);
	return result;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_the_stream_replays_to_the_golden_hashes),
	OT_TEST_CASE(test_two_replays_in_one_process_agree_on_every_tick),
	OT_TEST_CASE(test_the_stream_destroys_a_unit_while_it_moves),
};

int main(int argc, char **argv)
{
	if (argc == WRITE_ARGC && strcmp(argv[FLAG_ARG], k_write_flag) == 0) {
		return write_golden(argv[DIR_ARG]);
	}
	if (argc != 1) {
		(void)fprintf(stderr, "usage: %s [%s DIR]\n", argv[0], k_write_flag);
		return USAGE_EXIT;
	}
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
