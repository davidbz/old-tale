#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "spritetracer/tracer.h"

enum {
	NO_RAMP = -1,
};

static int32_t find_ramp(const core_palette *palette, core_str name)
{
	for (int32_t r = 0; r < palette->ramp_count; r++) {
		if (core_str_same(palette->ramp_name[r], name)) {
			return r;
		}
	}
	return NO_RAMP;
}

static OT_MUST_USE ot_err require_ramp(
	const core_palette *palette, core_str name, ot_err missing, int32_t *ramp, core_str *unknown_ramp)
{
	const int32_t found = find_ramp(palette, name);
	if (found == NO_RAMP) {
		*unknown_ramp = name;
		return missing;
	}
	*ramp = found;
	return OT_OK;
}

static OT_MUST_USE ot_err require_weathering_ramp(
	const core_palette *palette, const char *name, int32_t *ramp, core_str *unknown_ramp)
{
	const core_str wanted = { .ptr = name, .len = (int32_t)strlen(name) };
	return require_ramp(palette, wanted, OT_ERR_PALETTE_NO_WEATHERING_RAMP, ramp, unknown_ramp);
}

static OT_MUST_USE ot_err require_weathering_ramps(
	const core_palette *palette, tracer_ramps *ramps, core_str *unknown_ramp)
{
	ot_err err = require_weathering_ramp(palette, "mud", &ramps->mud, unknown_ramp);
	if (err != OT_OK) {
		return err;
	}
	err = require_weathering_ramp(palette, "rust", &ramps->rust, unknown_ramp);
	if (err != OT_OK) {
		return err;
	}
	return require_weathering_ramp(palette, "grey", &ramps->grey, unknown_ramp);
}

ot_err tracer_ramps_init(
	const tracer_model *model, const core_palette *palette, tracer_ramps *out, core_str *unknown_ramp)
{
	tracer_ramps ramps = { .material = { 0 } };
	ot_err err = require_weathering_ramps(palette, &ramps, unknown_ramp);
	if (err != OT_OK) {
		return err;
	}
	for (int32_t m = 0; m < model->material_count; m++) {
		err =
			require_ramp(palette, model->material_ramp[m], OT_ERR_MODEL_UNKNOWN_RAMP, &ramps.material[m], unknown_ramp);
		if (err != OT_OK) {
			return err;
		}
		ramps.pattern[m] = ramps.material[m];
		if (model->material_pattern[m] != TRACER_PATTERN_CAMO) {
			continue;
		}
		err = require_ramp(
			palette, model->material_pattern_ramp[m], OT_ERR_MODEL_UNKNOWN_RAMP, &ramps.pattern[m], unknown_ramp);
		if (err != OT_OK) {
			return err;
		}
	}
	*out = ramps;
	return OT_OK;
}
