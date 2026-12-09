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
	HEX_BASE = 16,
	HEX64_DIGITS = 16,
	HEX_DIGIT_BITS = 4,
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
static const char k_hex_digits[] = "0123456789abcdef";
/* Each run of digits is a zero-padded number, so it compares as text with the same run of the bounds. */
static const char k_time_min[] = "0000-01-01T00:00:00.000Z";
static const char k_time_max[] = "9999-12-31T23:59:59.999Z";

typedef struct reader {
	const core_tbl *tbl;
	sim_stream_header header;
	int32_t line;
	int32_t section_line;
	int32_t field;
	int32_t field_end;
} reader;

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
