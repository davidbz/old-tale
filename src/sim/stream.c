#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "sim/read.h"
#include "sim/sim.h"

#define COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))

enum {
	WHOLE_FILE_LINE = 1,
	KIND_FIELDS = 2,
	AXIS_X = 0,
	AXIS_Y = 1,
	AXES = 2,
	HEX_BASE = 16,
	HEX64_DIGITS = 16,
	HEX_DIGIT_BITS = 4,
	DECIMAL_BASE = 10,
	U64_DIGITS = 20,
	KEY_SIZE = 16,
};

typedef enum header_key {
	KEY_VERSION,
	KEY_GAME,
	KEY_TABLES,
	KEY_MAP,
	KEY_SEED,
	KEY_PLAYERS,
	KEY_CHEATS,
	KEY_START,
	HEADER_KEYS,
} header_key;

typedef enum header_type {
	HEADER_VERSION,
	HEADER_TEXT,
	HEADER_NAME,
	HEADER_TIME,
	HEADER_HEX64,
	HEADER_PLAYERS,
	HEADER_FLAG,
} header_type;

typedef struct header_field {
	const char *key;
	header_type type;
	size_t offset;
} header_field;

static const header_field k_header_fields[HEADER_KEYS] = {
	[KEY_VERSION] = { "version", HEADER_VERSION, 0 },
	[KEY_GAME] = { "game", HEADER_TEXT, offsetof(sim_stream_header, game) },
	[KEY_TABLES] = { "tables", HEADER_HEX64, offsetof(sim_stream_header, tables) },
	[KEY_MAP] = { "map", HEADER_NAME, offsetof(sim_stream_header, map) },
	[KEY_SEED] = { "seed", HEADER_HEX64, offsetof(sim_stream_header, seed) },
	[KEY_PLAYERS] = { "players", HEADER_PLAYERS, offsetof(sim_stream_header, player_count) },
	[KEY_CHEATS] = { "cheats", HEADER_FLAG, offsetof(sim_stream_header, cheats) },
	[KEY_START] = { "start", HEADER_TIME, offsetof(sim_stream_header, start) },
};

static const char k_header_kind[] = "stream";
static const char k_tick_kind[] = "tick";
static const char k_hex_digits[] = "0123456789abcdef";
static const uint64_t k_hex_digit_mask = 0xFU;
/* Each run of digits is a zero-padded number, so it compares as text with the same run of the bounds. */
static const char k_time_min[] = "0000-01-01T00:00:00.000Z";
static const char k_time_max[] = "9999-12-31T23:59:59.999Z";

static const char *const k_kind_names[SIM_CMD_COUNT] = {
	[SIM_CMD_SPAWN] = "spawn",
	[SIM_CMD_STOP] = "stop",
	[SIM_CMD_DESTROY] = "destroy",
	[SIM_CMD_MOVE] = "move",
};

typedef struct reader {
	const core_tbl *tbl;
	sim_match match;
	sim_stream_header header;
	sim_stream *out;
	int32_t line;
	int32_t section_line;
	int32_t field;
	int32_t field_end;
} reader;

typedef struct text_out {
	char *buf;
	int32_t cap;
	int32_t len;
} text_out;

typedef struct command_field {
	const char *name;
	ot_err (*read)(const reader *r, core_str value, sim_command *out);
	void (*write)(text_out *t, const sim_units *units, const sim_command *command);
} command_field;

static void put_char(text_out *t, char c)
{
	assert(t->len < INT32_MAX);
	if (t->len < t->cap) {
		t->buf[t->len] = c;
	}
	t->len++;
}

static void put_str(text_out *t, core_str s)
{
	for (int32_t i = 0; i < s.len; i++) {
		put_char(t, s.ptr[i]);
	}
}

static void put_text(text_out *t, const char *text)
{
	put_str(t, (core_str){ text, (int32_t)strlen(text) });
}

static void put_decimal(text_out *t, uint64_t value)
{
	char digits[U64_DIGITS];
	int32_t count = 0;
	do {
		digits[count] = (char)('0' + (value % DECIMAL_BASE));
		value /= DECIMAL_BASE;
		count++;
	} while (value > 0);
	while (count > 0) {
		count--;
		put_char(t, digits[count]);
	}
}

static void put_hex64(text_out *t, uint64_t value)
{
	for (int32_t digit = HEX64_DIGITS - 1; digit >= 0; digit--) {
		put_char(t, k_hex_digits[(value >> (uint32_t)(digit * HEX_DIGIT_BITS)) & k_hex_digit_mask]);
	}
}

static void put_command_key(text_out *t, uint32_t index, const char *name)
{
	put_char(t, 'c');
	put_decimal(t, index);
	put_char(t, '_');
	put_text(t, name);
}

static OT_MUST_USE ot_err read_u8(core_str value, int64_t min, int64_t max, uint8_t *out)
{
	assert(max <= UINT8_MAX);
	int64_t parsed = 0;
	const ot_err err = sim_read_int(value, min, max, &parsed);
	if (err != OT_OK) {
		return err;
	}
	*out = (uint8_t)parsed;
	return OT_OK;
}

static OT_MUST_USE ot_err read_hex64(core_str value, uint64_t *out)
{
	if (value.len != HEX64_DIGITS) {
		return OT_ERR_TBL_VALUE;
	}
	uint64_t result = 0;
	for (int32_t i = 0; i < value.len; i++) {
		const char *digit = memchr(k_hex_digits, value.ptr[i], HEX_BASE);
		if (digit == NULL) {
			return OT_ERR_TBL_VALUE;
		}
		result = (result << (uint32_t)HEX_DIGIT_BITS) | (uint64_t)(digit - k_hex_digits);
	}
	*out = result;
	return OT_OK;
}

static OT_MUST_USE ot_err read_version(core_str value)
{
	int64_t version = 0;
	const ot_err err = core_tbl_int(value, &version);
	if (err != OT_OK) {
		return err;
	}
	if (version != SIM_STREAM_VERSION) {
		return OT_ERR_SIM_STREAM_VERSION;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_flag(core_str value, bool *out)
{
	uint8_t flag = 0;
	const ot_err err = read_u8(value, 0, 1, &flag);
	if (err != OT_OK) {
		return err;
	}
	*out = (bool)(flag == 1);
	return OT_OK;
}

static bool is_digit(char c)
{
	return (bool)(c >= '0' && c <= '9');
}

static bool in_time_bounds(core_str value, int32_t start, int32_t end)
{
	const char *run = value.ptr + start;
	const size_t len = (size_t)(end - start);
	return (bool)(memcmp(run, k_time_min + start, len) >= 0 && memcmp(run, k_time_max + start, len) <= 0);
}

static bool fits_place(char c, char place)
{
	if (is_digit(place)) {
		return is_digit(c);
	}
	return (bool)(c == place);
}

static OT_MUST_USE ot_err check_time(core_str value)
{
	if (value.len != COUNT(k_time_min) - 1) {
		return OT_ERR_TBL_VALUE;
	}
	int32_t run_start = 0;
	for (int32_t i = 0; i < value.len; i++) {
		if (!fits_place(value.ptr[i], k_time_min[i])) {
			return OT_ERR_TBL_VALUE;
		}
		if (is_digit(k_time_min[i])) {
			continue;
		}
		if (!in_time_bounds(value, run_start, i)) {
			return OT_ERR_SIM_TABLE_RANGE;
		}
		run_start = i + 1;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_text(ot_err check, core_str value, core_str *out)
{
	if (check != OT_OK) {
		return check;
	}
	*out = value;
	return OT_OK;
}

static OT_MUST_USE ot_err read_header_value(const header_field *field, core_str value, sim_stream_header *header)
{
	void *slot = (char *)header + field->offset;
	switch (field->type) {
	case HEADER_VERSION:
		return read_version(value);
	case HEADER_TEXT:
		return read_text(OT_OK, value, slot);
	case HEADER_NAME:
		return read_text(core_tbl_check_name(value), value, slot);
	case HEADER_TIME:
		return read_text(check_time(value), value, slot);
	case HEADER_HEX64:
		return read_hex64(value, slot);
	case HEADER_PLAYERS:
		return read_u8(value, 1, SIM_MAX_PLAYERS, slot);
	case HEADER_FLAG:
		return read_flag(value, slot);
	}
	assert(false);
	return OT_ERR_TBL_VALUE;
}

static OT_MUST_USE ot_err read_player(const reader *r, core_str value, sim_command *out)
{
	(void)r;
	return read_u8(value, 0, UINT8_MAX, &out->player);
}

static OT_MUST_USE ot_err read_kind(const reader *r, core_str value, sim_command *out)
{
	(void)r;
	for (int32_t kind = 0; kind < SIM_CMD_COUNT; kind++) {
		if (core_str_eq(value, k_kind_names[kind])) {
			out->kind = (uint8_t)kind;
			return OT_OK;
		}
	}
	return OT_ERR_SIM_COMMAND_KIND;
}

static OT_MUST_USE ot_err read_unit(const reader *r, core_str value, sim_command *out)
{
	const sim_units *units = r->match.units;
	for (uint32_t type = 0; type < units->count; type++) {
		if (core_str_same(value, units->name[type])) {
			out->unit_type = (uint8_t)type;
			return OT_OK;
		}
	}
	return OT_ERR_SIM_SPAWN_UNIT_TYPE;
}

static OT_MUST_USE ot_err read_handle(core_str item, sim_entity *out)
{
	const int32_t colon = core_str_find(item, ':');
	if (colon < 0) {
		return OT_ERR_TBL_VALUE;
	}
	int64_t index = 0;
	int64_t generation = 0;
	ot_err err = sim_read_int(core_str_slice(item, 0, colon), 0, SIM_MAX_ENTITIES - 1, &index);
	if (err != OT_OK) {
		return err;
	}
	err = sim_read_int(core_str_slice(item, colon + 1, item.len), 1, UINT16_MAX, &generation);
	if (err != OT_OK) {
		return err;
	}
	*out = sim_entity_make((uint32_t)index, (uint16_t)generation);
	return OT_OK;
}

static OT_MUST_USE ot_err read_units(const reader *r, core_str value, sim_command *out)
{
	(void)r;
	int32_t start = 0;
	int32_t count = 0;
	bool more = true;
	while (more) {
		if (count == SIM_COMMAND_MAX_ENTITIES) {
			return OT_ERR_SIM_COMMAND_ENTITY_COUNT;
		}
		const int32_t space = core_str_find(core_str_slice(value, start, value.len), ' ');
		more = (bool)(space >= 0);
		const int32_t end = more ? start + space : value.len;
		const ot_err err = read_handle(core_str_slice(value, start, end), &out->entities[count]);
		if (err != OT_OK) {
			return err;
		}
		count++;
		start = end + 1;
	}
	out->entity_count = (uint8_t)count;
	return OT_OK;
}

static OT_MUST_USE ot_err read_target(const reader *r, core_str value, sim_command *out)
{
	(void)r;
	int64_t target[AXES];
	const ot_err err = core_tbl_ints(value, target, AXES);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t axis = 0; axis < AXES; axis++) {
		if (target[axis] < 0 || target[axis] > UINT8_MAX) {
			return OT_ERR_SIM_TABLE_RANGE;
		}
	}
	out->target_x = (uint8_t)target[AXIS_X];
	out->target_y = (uint8_t)target[AXIS_Y];
	return OT_OK;
}

static void write_player(text_out *t, const sim_units *units, const sim_command *command)
{
	(void)units;
	put_decimal(t, command->player);
}

static void write_kind(text_out *t, const sim_units *units, const sim_command *command)
{
	(void)units;
	put_text(t, k_kind_names[command->kind]);
}

static void write_unit(text_out *t, const sim_units *units, const sim_command *command)
{
	assert(command->unit_type < units->count);
	put_str(t, units->name[command->unit_type]);
}

static void write_units(text_out *t, const sim_units *units, const sim_command *command)
{
	(void)units;
	assert(command->entity_count >= 1 && command->entity_count <= SIM_COMMAND_MAX_ENTITIES);
	for (uint32_t i = 0; i < command->entity_count; i++) {
		if (i > 0) {
			put_char(t, ' ');
		}
		put_decimal(t, sim_entity_index(command->entities[i]));
		put_char(t, ':');
		put_decimal(t, sim_entity_generation(command->entities[i]));
	}
}

static void write_target(text_out *t, const sim_units *units, const sim_command *command)
{
	(void)units;
	put_decimal(t, command->target_x);
	put_char(t, ' ');
	put_decimal(t, command->target_y);
}

static const command_field k_player = { "player", read_player, write_player };
static const command_field k_kind = { "kind", read_kind, write_kind };
static const command_field k_unit = { "unit", read_unit, write_unit };
static const command_field k_units = { "units", read_units, write_units };
static const command_field k_target = { "target", read_target, write_target };

static const command_field *const k_command_head[] = { &k_player, &k_kind };
static const command_field *const k_kind_fields[SIM_CMD_COUNT][KIND_FIELDS] = {
	[SIM_CMD_SPAWN] = { &k_unit, &k_target },
	[SIM_CMD_STOP] = { &k_units, NULL },
	[SIM_CMD_DESTROY] = { &k_units, NULL },
	[SIM_CMD_MOVE] = { &k_units, &k_target },
};

static void enter_section(reader *r, const core_tbl_section *section)
{
	r->line = section->line;
	r->section_line = section->line;
	r->field = section->first_field;
	r->field_end = section->first_field + section->field_count;
}

static int32_t current_line(const reader *r)
{
	if (r->field == r->field_end) {
		return r->section_line;
	}
	return r->tbl->fields[r->field].line;
}

static OT_MUST_USE ot_err take_value(reader *r, core_str key, core_str *value)
{
	r->line = current_line(r);
	if (r->field == r->field_end) {
		return OT_ERR_SIM_TABLE_MISSING_KEY;
	}
	const core_tbl_field *field = &r->tbl->fields[r->field];
	if (!core_str_same(field->key, key)) {
		return OT_ERR_SIM_TABLE_UNKNOWN_KEY;
	}
	r->field++;
	*value = field->value;
	return OT_OK;
}

static OT_MUST_USE ot_err read_header(reader *r)
{
	if (r->tbl->section_count == 0) {
		return OT_ERR_SIM_TABLE_MISSING_SECTION;
	}
	const core_tbl_section *section = &r->tbl->sections[0];
	enter_section(r, section);
	if (!core_str_eq(section->kind, k_header_kind)) {
		return OT_ERR_SIM_TABLE_MISSING_SECTION;
	}
	if (section->name.len > 0) {
		return OT_ERR_SIM_TABLE_SECTION_NAME;
	}
	for (int32_t i = 0; i < HEADER_KEYS; i++) {
		const header_field *field = &k_header_fields[i];
		core_str value;
		ot_err err = take_value(r, (core_str){ field->key, (int32_t)strlen(field->key) }, &value);
		if (err != OT_OK) {
			return err;
		}
		err = read_header_value(field, value, &r->header);
		if (err != OT_OK) {
			return err;
		}
	}
	r->line = current_line(r);
	if (r->field < r->field_end) {
		return OT_ERR_SIM_TABLE_UNKNOWN_KEY;
	}
	return OT_OK;
}

static OT_MUST_USE ot_err read_command_field(reader *r, uint32_t index, const command_field *field, sim_command *out)
{
	char key[KEY_SIZE];
	text_out t = { key, KEY_SIZE, 0 };
	put_command_key(&t, index, field->name);
	assert(t.len <= KEY_SIZE);
	core_str value;
	const ot_err err = take_value(r, (core_str){ key, t.len }, &value);
	if (err != OT_OK) {
		return err;
	}
	return field->read(r, value, out);
}

static OT_MUST_USE ot_err read_command(reader *r, uint32_t index, sim_command *out)
{
	memset(out, 0, sizeof *out);
	const int32_t first_line = current_line(r);
	for (int32_t i = 0; i < COUNT(k_command_head); i++) {
		const ot_err err = read_command_field(r, index, k_command_head[i], out);
		if (err != OT_OK) {
			return err;
		}
	}
	const command_field *const *rest = k_kind_fields[out->kind];
	for (int32_t i = 0; i < KIND_FIELDS && rest[i] != NULL; i++) {
		const ot_err err = read_command_field(r, index, rest[i], out);
		if (err != OT_OK) {
			return err;
		}
	}
	r->line = first_line;
	return sim_command_check(out, &r->match);
}

static OT_MUST_USE ot_err read_commands(reader *r, sim_stream_tick *tick)
{
	sim_stream *out = r->out;
	tick->first = (uint32_t)out->command_count;
	tick->count = 0;
	do {
		r->line = current_line(r);
		if (tick->count == SIM_MAX_COMMANDS) {
			return OT_ERR_SIM_STREAM_TICK_FULL;
		}
		if (out->command_count == out->command_capacity) {
			return OT_ERR_TBL_FULL;
		}
		const ot_err err = read_command(r, tick->count, &out->commands[out->command_count]);
		if (err != OT_OK) {
			return err;
		}
		out->command_count++;
		tick->count++;
	} while (r->field < r->field_end);
	return OT_OK;
}

static OT_MUST_USE ot_err read_tick(reader *r, const core_tbl_section *section)
{
	sim_stream *out = r->out;
	enter_section(r, section);
	if (!core_str_eq(section->kind, k_tick_kind)) {
		return OT_ERR_SIM_TABLE_UNKNOWN_SECTION;
	}
	if (section->name.len == 0) {
		return OT_ERR_SIM_TABLE_SECTION_NAME;
	}
	int64_t tick = 0;
	ot_err err = sim_read_int(section->name, 0, UINT32_MAX, &tick);
	if (err != OT_OK) {
		return err;
	}
	if (out->tick_count > 0 && tick <= out->ticks[out->tick_count - 1].tick) {
		return OT_ERR_SIM_STREAM_TICK_ORDER;
	}
	if (out->tick_count == out->tick_capacity) {
		return OT_ERR_TBL_FULL;
	}
	sim_stream_tick *slot = &out->ticks[out->tick_count];
	slot->tick = (uint32_t)tick;
	err = read_commands(r, slot);
	if (err != OT_OK) {
		return err;
	}
	out->tick_count++;
	return OT_OK;
}

static OT_MUST_USE ot_err read_stream(reader *r)
{
	ot_err err = read_header(r);
	if (err != OT_OK) {
		return err;
	}
	if (r->header.tables != sim_tables_hash(r->match.terrain, r->match.units)) {
		r->line = r->tbl->fields[r->tbl->sections[0].first_field + KEY_TABLES].line;
		return OT_ERR_SIM_STREAM_TABLES;
	}
	r->match.seed = r->header.seed;
	r->match.player_count = r->header.player_count;
	r->match.cheats = r->header.cheats;
	for (int32_t i = 1; err == OT_OK && i < r->tbl->section_count; i++) {
		err = read_tick(r, &r->tbl->sections[i]);
	}
	return err;
}

ot_err sim_stream_header_parse(
	const char *text, int32_t len, core_tbl *tbl, sim_stream_header *out, int32_t *error_line)
{
	ot_err err = core_tbl_parse(text, len, tbl, error_line);
	if (err != OT_OK) {
		return err;
	}
	reader r = { .tbl = tbl, .line = WHOLE_FILE_LINE };
	err = read_header(&r);
	if (err != OT_OK) {
		*error_line = r.line;
		return err;
	}
	*out = r.header;
	return OT_OK;
}

ot_err sim_stream_parse(const char *text, int32_t len, const sim_map *map, const sim_terrain *terrain,
	const sim_units *units, core_tbl *tbl, sim_stream *out, int32_t *error_line)
{
	out->tick_count = 0;
	out->command_count = 0;
	ot_err err = core_tbl_parse(text, len, tbl, error_line);
	if (err != OT_OK) {
		return err;
	}
	reader r = {
		.tbl = tbl,
		.match = { .map = map, .terrain = terrain, .units = units },
		.out = out,
		.line = WHOLE_FILE_LINE,
	};
	err = read_stream(&r);
	if (err != OT_OK) {
		out->tick_count = 0;
		out->command_count = 0;
		*error_line = r.line;
		return err;
	}
	out->header = r.header;
	return OT_OK;
}

static void write_header_value(text_out *t, const header_field *field, const sim_stream_header *header)
{
	const void *slot = (const char *)header + field->offset;
	switch (field->type) {
	case HEADER_VERSION:
		put_decimal(t, SIM_STREAM_VERSION);
		return;
	case HEADER_TEXT:
	case HEADER_NAME:
	case HEADER_TIME:
		put_str(t, *(const core_str *)slot);
		return;
	case HEADER_HEX64:
		put_hex64(t, *(const uint64_t *)slot);
		return;
	case HEADER_PLAYERS:
		put_decimal(t, *(const uint8_t *)slot);
		return;
	case HEADER_FLAG:
		put_decimal(t, *(const bool *)slot ? 1U : 0U);
		return;
	}
}

static void write_header(text_out *t, const sim_stream_header *header)
{
	put_char(t, '[');
	put_text(t, k_header_kind);
	put_text(t, "]\n");
	for (int32_t i = 0; i < HEADER_KEYS; i++) {
		put_text(t, k_header_fields[i].key);
		put_text(t, CORE_TBL_FIELD_SEPARATOR);
		write_header_value(t, &k_header_fields[i], header);
		put_char(t, '\n');
	}
}

static void write_command_field(
	text_out *t, const sim_units *units, uint32_t index, const command_field *field, const sim_command *command)
{
	put_command_key(t, index, field->name);
	put_text(t, CORE_TBL_FIELD_SEPARATOR);
	field->write(t, units, command);
	put_char(t, '\n');
}

static void write_command(text_out *t, const sim_units *units, uint32_t index, const sim_command *command)
{
	assert(command->kind < SIM_CMD_COUNT);
	for (int32_t i = 0; i < COUNT(k_command_head); i++) {
		write_command_field(t, units, index, k_command_head[i], command);
	}
	const command_field *const *rest = k_kind_fields[command->kind];
	for (int32_t i = 0; i < KIND_FIELDS && rest[i] != NULL; i++) {
		write_command_field(t, units, index, rest[i], command);
	}
}

static void write_tick(text_out *t, const sim_stream *stream, const sim_units *units, const sim_stream_tick *tick)
{
	assert(tick->count >= 1 && tick->count <= SIM_MAX_COMMANDS);
	assert(tick->first + tick->count <= (uint32_t)stream->command_count);
	put_text(t, "\n[");
	put_text(t, k_tick_kind);
	put_char(t, ' ');
	put_decimal(t, tick->tick);
	put_text(t, "]\n");
	for (uint32_t i = 0; i < tick->count; i++) {
		write_command(t, units, i, &stream->commands[tick->first + i]);
	}
}

ot_err sim_stream_write(const sim_stream *stream, const sim_units *units, char *buf, int32_t cap, int32_t *len)
{
	assert(cap >= 0 && (buf != NULL || cap == 0));
	text_out t = { buf, cap, 0 };
	write_header(&t, &stream->header);
	for (int32_t i = 0; i < stream->tick_count; i++) {
		assert(i == 0 || stream->ticks[i - 1].tick < stream->ticks[i].tick);
		write_tick(&t, stream, units, &stream->ticks[i]);
	}
	*len = t.len;
	if (t.len > cap) {
		return OT_ERR_NO_MEMORY;
	}
	return OT_OK;
}
