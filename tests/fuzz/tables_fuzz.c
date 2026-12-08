#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/fx.h"
#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "fuzz_target.h"
#include "sim/sim.h"

enum {
	SENTINEL_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
};

static const ot_err k_errors[] = {
	OT_ERR_TBL_SYNTAX,
	OT_ERR_TBL_NUL,
	OT_ERR_TBL_CR,
	OT_ERR_TBL_NO_SECTION,
	OT_ERR_TBL_DUPLICATE_SECTION,
	OT_ERR_TBL_DUPLICATE_KEY,
	OT_ERR_TBL_FULL,
	OT_ERR_TBL_VALUE,
	OT_ERR_TBL_RANGE,
	OT_ERR_SIM_TABLE_UNKNOWN_SECTION,
	OT_ERR_SIM_TABLE_SECTION_NAME,
	OT_ERR_SIM_TABLE_UNKNOWN_KEY,
	OT_ERR_SIM_TABLE_MISSING_KEY,
	OT_ERR_SIM_TABLE_MISSING_SECTION,
	OT_ERR_SIM_TABLE_RANGE,
	OT_ERR_SIM_UNIT_MOVEMENT,
};

static void fail(const char *check, ot_err err)
{
	(void)fprintf(stderr, "tables_fuzz: %s (returned %s)\n", check, ot_err_str(err));
	abort();
}

static bool is_listed(ot_err err)
{
	for (size_t i = 0; i < sizeof k_errors / sizeof k_errors[0]; i++) {
		if (k_errors[i] == err) {
			return true;
		}
	}
	return false;
}

static int32_t line_count(const uint8_t *data, size_t size)
{
	int32_t lines = 1;
	for (size_t i = 0; i < size; i++) {
		lines += data[i] == '\n' ? 1 : 0;
	}
	return lines;
}

static bool is_untouched(const void *object, size_t size)
{
	const uint8_t *bytes = object;
	for (size_t i = 0; i < size; i++) {
		if (bytes[i] != UNTOUCHED_BYTE) {
			return false;
		}
	}
	return true;
}

static void check_failure(ot_err err, int32_t line, const void *out, size_t out_size, const uint8_t *data, size_t size)
{
	if (!is_listed(err)) {
		fail("a parser returns only table errors", err);
	}
	if (line < 1 || line > line_count(data, size)) {
		fail("an error names a line of the input", err);
	}
	if (!is_untouched(out, out_size)) {
		fail("an error leaves the output untouched", err);
	}
}

static bool is_name_in(core_str name, const uint8_t *data, size_t size)
{
	const uint8_t *start = (const uint8_t *)name.ptr;
	const bool inside = (bool)(name.len > 0 && start >= data && start + name.len <= data + size);
	return (bool)(inside && core_tbl_check_name(name) == OT_OK);
}

static void check_names(const core_str *names, uint32_t count, uint32_t max, const uint8_t *data, size_t size)
{
	if (count < 1 || count > max) {
		fail("a table holds from 1 to its limit", OT_OK);
	}
	for (uint32_t i = 0; i < count; i++) {
		if (!is_name_in(names[i], data, size)) {
			fail("a record's name is a name in the input", OT_OK);
		}
		for (uint32_t other = 0; other < i; other++) {
			if (core_str_same(names[i], names[other])) {
				fail("every record has its own name", OT_OK);
			}
		}
	}
}

static void check_unit_types(const sim_units *units, const uint8_t *data, size_t size)
{
	for (uint32_t i = 0; i < units->count; i++) {
		const sim_unit_type *type = &units->type[i];
		if (type->tiles_per_tick < 1 || type->tiles_per_tick > CORE_FX_ONE) {
			fail("a unit moves from 1/65536 to 1 tile per tick", OT_OK);
		}
		if (type->turn_per_tick < 1 || type->turn_per_tick > CORE_ANGLE_HALF_TURN) {
			fail("a unit turns from 1 binary angle to half a turn per tick", OT_OK);
		}
		if (type->movement >= SIM_MOVEMENT_COUNT || !is_name_in(units->sheet[i], data, size)) {
			fail("a unit has a movement class and a sheet name", OT_OK);
		}
	}
}

static void fuzz_terrain(const uint8_t *data, size_t size)
{
	sim_terrain terrain;
	memset(&terrain, UNTOUCHED_BYTE, sizeof terrain);
	int32_t line = SENTINEL_LINE;
	const ot_err err = sim_terrain_parse((const char *)data, (int32_t)size, &terrain, &line);
	if (err != OT_OK) {
		check_failure(err, line, &terrain, sizeof terrain, data, size);
		return;
	}
	if (line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_names(terrain.name, terrain.count, SIM_MAX_TERRAINS, data, size);
}

static void fuzz_units(const uint8_t *data, size_t size)
{
	sim_units units;
	memset(&units, UNTOUCHED_BYTE, sizeof units);
	int32_t line = SENTINEL_LINE;
	const ot_err err = sim_units_parse((const char *)data, (int32_t)size, &units, &line);
	if (err != OT_OK) {
		check_failure(err, line, &units, sizeof units, data, size);
		return;
	}
	if (line != SENTINEL_LINE) {
		fail("OT_OK leaves error_line untouched", err);
	}
	check_names(units.name, units.count, SIM_MAX_UNIT_TYPES, data, size);
	check_unit_types(&units, data, size);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > INT32_MAX) {
		return 0;
	}
	fuzz_terrain(data, size);
	fuzz_units(data, size);
	return 0;
}
