#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/palette.h"
#include "core/str.h"
#include "ot_test.h"
#include "spritetracer/tracer.h"

#define HEAD "[palette]\nversion = 1\n"
#define GREY_SHADES "161718 2d3033 45484e 5c6168 747a83 8e949b a9adb3 c4c6ca"
#define GREY "[ramp grey]\nshades = " GREY_SHADES "\n"
#define GREY_TAIL "45484e 5c6168 747a83 8e949b a9adb3 c4c6ca"
#define MUD "[ramp mud]\nshades = 171412 2e2822 453c32 5d4f42 746352 8c7761 a18a74 b19e8b\n"
#define MUD_WITH_GREY "[ramp mud]\nshades = 171412 2e2822 453c32 5d4f42 746352 8c7761 a18a74 161718\n"
#define TWO_RAMPS HEAD GREY MUD
#define FACTION_RAMP "[ramp faction]\nfaction = west\n"
#define WEST_SHADES "060a0e 0e1621 162233 1e2f45 263b58 2d486a 35547c 3d618f"
#define WEST "[faction west]\nshades = " WEST_SHADES "\n"
#define WEST_ALT "[faction west_alt]\nshades = 060609 0f1017 181925 202333 292c40 32364e 3b3f5c 44496a\n"
#define PALETTE TWO_RAMPS FACTION_RAMP WEST
#define CONTRACT HEAD GREY FACTION_RAMP WEST WEST_ALT
#define RUST "[ramp rust]\nshades = 191210 30221c 463129 5d4134 75503f 8d5e4a a66d54 b58069\n"
#define WEATHERING HEAD GREY MUD RUST FACTION_RAMP WEST
#define MODEL_TAIL \
	"seed = 1\nmud = 0\ndust = 0\nrust = 0\nscorch = 0\nsoot = 0\n" \
	"[part hull]\nshape = box\nsize = 1 1 1\ntransform = 1 0 0 0 0 1 0 0 0 0 1 0\nmaterial = paint\n"
#define MODEL(ramps) "[model]\nversion = 1\nground = 0\n[material paint]\n" ramps MODEL_TAIL
#define CAMO_IN_SNOW MODEL("ramp = faction\npattern = camo\npattern_ramp = snow\n")
#define FACTION_PAINT MODEL("ramp = faction\npattern = solid\n")

enum {
	UNTOUCHED_LINE = -7,
	UNTOUCHED_BYTE = 0xa5,
	NO_FAILED_CASE = -1,
	FULL_TEXT = 8192,
	SECTION_LINES = 2,
	WHOLE_FILE_LINE = 1,
	PALETTE_LINE = 1,
	VERSION_LINE = 2,
	AFTER_HEAD_LINE = 3,
	GREY_SHADES_LINE = 4,
	MUD_SHADES_LINE = 6,
	AFTER_TWO_RAMPS_LINE = 7,
	FACTION_KEY_LINE = 8,
	AFTER_PALETTE_LINE = 11,
	PALETTE_RAMPS = 3,
	CONTRACT_RAMPS = 2,
	CONTRACT_FACTION_RAMP = 1,
	CONTRACT_FACTIONS = 2,
	GREY_RAMP = 0,
	MUD_RAMP = 1,
	RUST_RAMP = 2,
	FACTION_RAMP_INDEX = 3,
	NO_RAMP = -1,
	SECOND_RAMP_FIRST_COLOR = CORE_PALETTE_FIRST_RAMP_COLOR + CORE_PALETTE_SHADES,
	THIRD_RAMP_FIRST_COLOR = SECOND_RAMP_FIRST_COLOR + CORE_PALETTE_SHADES,
};

typedef struct load_case {
	const char *text;
	ot_err err;
	int32_t line;
} load_case;

typedef struct weathering_case {
	const char *palette;
	const char *unknown_ramp;
	ot_err err;
	int32_t mud;
	int32_t rust;
	int32_t grey;
} weathering_case;

typedef struct ramp_case {
	const char *model;
	ot_err err;
	const char *unknown_ramp;
	int32_t ramp;
	int32_t pattern_ramp;
} ramp_case;

static const load_case k_errors[] = {
	{ TWO_RAMPS "[colour red]\n", OT_ERR_PALETTE_UNKNOWN_SECTION, AFTER_TWO_RAMPS_LINE },
	{ "[palette main]\nversion = 1\n", OT_ERR_PALETTE_SECTION_NAME, PALETTE_LINE },
	{ HEAD "[ramp]\nshades = " GREY_SHADES "\n", OT_ERR_PALETTE_SECTION_NAME, AFTER_HEAD_LINE },
	{ HEAD "colour = red\n", OT_ERR_PALETTE_UNKNOWN_KEY, AFTER_HEAD_LINE },
	{ HEAD "[ramp grey]\nshade = 161718\n", OT_ERR_PALETTE_UNKNOWN_KEY, GREY_SHADES_LINE },
	{ "[palette]\n" GREY, OT_ERR_PALETTE_MISSING_KEY, PALETTE_LINE },
	{ HEAD "[faction west]\n", OT_ERR_PALETTE_MISSING_KEY, AFTER_HEAD_LINE },
	{ HEAD "[faction west]\nshade = " WEST_SHADES "\n", OT_ERR_PALETTE_UNKNOWN_KEY, AFTER_HEAD_LINE + 1 },
	{ HEAD "[faction]\nshades = " WEST_SHADES "\n", OT_ERR_PALETTE_SECTION_NAME, AFTER_HEAD_LINE },
	{ HEAD "[ramp grey]\n", OT_ERR_PALETTE_RAMP, AFTER_HEAD_LINE },
	{ HEAD "[ramp faction]\nfaction = west\nshades = " WEST_SHADES "\n", OT_ERR_PALETTE_RAMP, AFTER_HEAD_LINE },
	{ TWO_RAMPS WEST, OT_ERR_PALETTE_FACTION, WHOLE_FILE_LINE },
	{ PALETTE "[ramp ally]\nfaction = west\n", OT_ERR_PALETTE_FACTION, AFTER_PALETTE_LINE + 1 },
	{ TWO_RAMPS "[ramp faction]\nfaction = north\n" WEST, OT_ERR_PALETTE_UNKNOWN_FACTION, FACTION_KEY_LINE },
	{ TWO_RAMPS "[ramp faction]\nfaction = West\n" WEST, OT_ERR_TBL_VALUE, FACTION_KEY_LINE },
	{ PALETTE "[faction east]\nshades = " GREY_SHADES "\n", OT_ERR_PALETTE_COLOR, AFTER_PALETTE_LINE + 1 },
	{ "[palette]\nversion = 2\n", OT_ERR_PALETTE_VERSION, VERSION_LINE },
	{ "[palette]\nversion = one\n", OT_ERR_TBL_VALUE, VERSION_LINE },
	{ GREY MUD, OT_ERR_PALETTE_NO_PALETTE_SECTION, WHOLE_FILE_LINE },
	{ HEAD GREY MUD_WITH_GREY, OT_ERR_PALETTE_COLOR, MUD_SHADES_LINE },
	{ HEAD "[ramp grey]\nshades = 161718 161718 " GREY_TAIL "\n", OT_ERR_PALETTE_COLOR, GREY_SHADES_LINE },
	{ HEAD "[ramp grey]\nshades = 000000 2d3033 " GREY_TAIL "\n", OT_ERR_PALETTE_COLOR, GREY_SHADES_LINE },
	{ HEAD "[ramp grey]\nshades = 161718 2d3033\n", OT_ERR_TBL_VALUE, GREY_SHADES_LINE },
	{ HEAD "[ramp grey]\nshades = " GREY_SHADES " d4d6da\n", OT_ERR_TBL_VALUE, GREY_SHADES_LINE },
	{ HEAD "[ramp grey]\nshades = 161718 2D3033 " GREY_TAIL "\n", OT_ERR_TBL_VALUE, GREY_SHADES_LINE },
	{ TWO_RAMPS GREY, OT_ERR_TBL_DUPLICATE_SECTION, AFTER_TWO_RAMPS_LINE },
};

static const uint32_t k_grey[] = { 0x161718, 0x2d3033, 0x45484e, 0x5c6168, 0x747a83, 0x8e949b, 0xa9adb3, 0xc4c6ca };
static const ramp_case k_ramps[] = {
	{ MODEL("ramp = faction\npattern = solid\n"), OT_OK, "", FACTION_RAMP_INDEX, FACTION_RAMP_INDEX },
	{ MODEL("ramp = faction\npattern = camo\npattern_ramp = grey\n"), OT_OK, "", FACTION_RAMP_INDEX, GREY_RAMP },
	{ MODEL("ramp = olive\npattern = solid\n"), OT_ERR_MODEL_UNKNOWN_RAMP, "olive", NO_RAMP, NO_RAMP },
	{ CAMO_IN_SNOW, OT_ERR_MODEL_UNKNOWN_RAMP, "snow", NO_RAMP, NO_RAMP },
};

static const weathering_case k_weathering[] = {
	{ HEAD GREY RUST FACTION_RAMP WEST, "mud", OT_ERR_PALETTE_NO_WEATHERING_RAMP, NO_RAMP, NO_RAMP, NO_RAMP },
	{ HEAD GREY MUD FACTION_RAMP WEST, "rust", OT_ERR_PALETTE_NO_WEATHERING_RAMP, NO_RAMP, NO_RAMP, NO_RAMP },
	{ HEAD MUD RUST FACTION_RAMP WEST, "grey", OT_ERR_PALETTE_NO_WEATHERING_RAMP, NO_RAMP, NO_RAMP, NO_RAMP },
	{ WEATHERING, "", OT_OK, MUD_RAMP, RUST_RAMP, GREY_RAMP },
};

static const uint32_t k_mud[] = { 0x171412, 0x2e2822, 0x453c32, 0x5d4f42, 0x746352, 0x8c7761, 0xa18a74, 0xb19e8b };
static const uint32_t k_west[] = { 0x060a0e, 0x0e1621, 0x162233, 0x1e2f45, 0x263b58, 0x2d486a, 0x35547c, 0x3d618f };
static const uint32_t k_west_alt[] = { 0x060609, 0x0f1017, 0x181925, 0x202333, 0x292c40, 0x32364e, 0x3b3f5c, 0x44496a };

static ot_err load(const char *text, core_palette *palette, int32_t *line)
{
	return core_palette_load(text, (int32_t)strlen(text), palette, line);
}

static int load_ok(const char *text, core_palette *palette)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(text, palette, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	return 0;
}

static int check_error(const load_case *c)
{
	core_palette palette;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(c->text, &palette, &line), c->err);
	OT_EXPECT_EQ_I64(line, c->line);
	return 0;
}

static bool same_shades(const uint32_t *a, const uint32_t *b)
{
	return (bool)(memcmp(a, b, sizeof(uint32_t) * CORE_PALETTE_SHADES) == 0);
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

static int write_palette(char *text, int32_t ramps, int32_t factions)
{
	const int32_t plain_ramps = ramps - 1;
	int len = snprintf(text, FULL_TEXT, "%s[ramp faction]\nfaction = s%d\n", HEAD, (int)plain_ramps);
	uint32_t color = 1;
	for (int32_t i = 0; i < plain_ramps + factions && len > 0 && len < FULL_TEXT; i++) {
		const char *kind = i < plain_ramps ? "ramp" : "faction";
		len += snprintf(text + len, (size_t)(FULL_TEXT - len), "[%s s%d]\nshades =", kind, (int)i);
		for (int32_t s = 0; s < CORE_PALETTE_SHADES && len > 0 && len < FULL_TEXT; s++) {
			len += snprintf(text + len, (size_t)(FULL_TEXT - len), " %06x", (unsigned)color);
			color++;
		}
		len += snprintf(text + len, (size_t)(FULL_TEXT - len), "\n");
	}
	OT_EXPECT(len > 0 && len < FULL_TEXT);
	return 0;
}

static int test_each_error_names_its_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_errors); i++) {
		const int64_t failed_case = check_error(&k_errors[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static int test_reads_the_ramps_in_file_order(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(PALETTE, &palette), 0);
	OT_EXPECT_EQ_I64(palette.ramp_count, PALETTE_RAMPS);
	OT_EXPECT(core_str_eq(palette.ramp_name[0], "grey"));
	OT_EXPECT(core_str_eq(palette.ramp_name[1], "mud"));
	OT_EXPECT(core_str_eq(palette.ramp_name[2], "faction"));
	return 0;
}

static int test_master_is_transparent_then_every_ramp_s_shades(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(PALETTE, &palette), 0);
	OT_EXPECT_EQ_I64(palette.color_count, CORE_PALETTE_FIRST_RAMP_COLOR + (PALETTE_RAMPS * CORE_PALETTE_SHADES));
	OT_EXPECT(same_shades(&palette.color[CORE_PALETTE_FIRST_RAMP_COLOR], k_grey));
	OT_EXPECT(same_shades(&palette.color[SECOND_RAMP_FIRST_COLOR], k_mud));
	OT_EXPECT(same_shades(&palette.color[THIRD_RAMP_FIRST_COLOR], k_west));
	return 0;
}

static int test_loads_the_contract_example(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(CONTRACT, &palette), 0);
	OT_EXPECT_EQ_I64(palette.ramp_count, CONTRACT_RAMPS);
	OT_EXPECT_EQ_I64(palette.color[CORE_PALETTE_TRANSPARENT], 0);
	OT_EXPECT(same_shades(&palette.color[SECOND_RAMP_FIRST_COLOR], k_west));
	return 0;
}

static int test_names_the_faction_ramp_and_each_faction(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(CONTRACT, &palette), 0);
	OT_EXPECT_EQ_I64(palette.faction_ramp, CONTRACT_FACTION_RAMP);
	OT_EXPECT_EQ_I64(palette.faction_count, CONTRACT_FACTIONS);
	OT_EXPECT(core_str_eq(palette.faction_name[1], "west_alt"));
	return 0;
}

static int test_keeps_each_faction_s_shades_for_repainting(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(CONTRACT, &palette), 0);
	OT_EXPECT(same_shades(palette.faction_shade[0], k_west));
	OT_EXPECT(same_shades(palette.faction_shade[1], k_west_alt));
	return 0;
}

static int test_reads_a_faction_written_before_its_ramp(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(HEAD WEST GREY FACTION_RAMP, &palette), 0);
	OT_EXPECT(same_shades(&palette.color[SECOND_RAMP_FIRST_COLOR], k_west));
	return 0;
}

static int test_holds_31_ramps(void)
{
	char text[FULL_TEXT];
	OT_EXPECT_EQ_I64(write_palette(text, CORE_PALETTE_MAX_RAMPS, 1), 0);
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(text, &palette), 0);
	OT_EXPECT_EQ_I64(palette.ramp_count, CORE_PALETTE_MAX_RAMPS);
	OT_EXPECT(palette.color_count <= CORE_PALETTE_MAX_COLORS);
	return 0;
}

static int test_rejects_a_32nd_ramp_past_256_colors(void)
{
	char text[FULL_TEXT];
	OT_EXPECT_EQ_I64(write_palette(text, CORE_PALETTE_MAX_RAMPS + 1, 1), 0);
	const load_case past = { text, OT_ERR_PALETTE_FULL, 1 + (SECTION_LINES * (1 + CORE_PALETTE_MAX_RAMPS)) };
	return check_error(&past);
}

static int test_holds_8_factions(void)
{
	char text[FULL_TEXT];
	OT_EXPECT_EQ_I64(write_palette(text, 1, CORE_PALETTE_MAX_FACTIONS), 0);
	core_palette palette;
	return load_ok(text, &palette);
}

static int test_rejects_a_9th_faction(void)
{
	char text[FULL_TEXT];
	OT_EXPECT_EQ_I64(write_palette(text, 1, CORE_PALETTE_MAX_FACTIONS + 1), 0);
	const load_case past = { text, OT_ERR_PALETTE_FULL, 1 + (SECTION_LINES * (1 + 1 + CORE_PALETTE_MAX_FACTIONS)) };
	return check_error(&past);
}

static int test_an_error_leaves_the_palette_untouched(void)
{
	core_palette palette;
	memset(&palette, UNTOUCHED_BYTE, sizeof(palette));
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(HEAD GREY MUD_WITH_GREY, &palette, &line), OT_ERR_PALETTE_COLOR);
	OT_EXPECT(is_untouched(&palette, sizeof(palette)));
	return 0;
}

static int check_ramps(const core_palette *palette, const ramp_case *c)
{
	tracer_model model;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(tracer_model_load(c->model, (int32_t)strlen(c->model), &model, &line), OT_OK);
	core_str unknown_ramp = { .ptr = "", .len = 0 };
	tracer_ramps ramps = { .material = { NO_RAMP }, .pattern = { NO_RAMP } };
	OT_EXPECT_EQ_I64(tracer_ramps_init(&model, palette, &ramps, &unknown_ramp), c->err);
	OT_EXPECT(core_str_eq(unknown_ramp, c->unknown_ramp));
	OT_EXPECT_EQ_I64(ramps.material[0], c->ramp);
	OT_EXPECT_EQ_I64(ramps.pattern[0], c->pattern_ramp);
	return 0;
}

static int test_a_model_uses_only_the_palette_s_ramps(void)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(WEATHERING, &palette), 0);
	for (size_t i = 0; i < OT_TEST_COUNT(k_ramps); i++) {
		const int64_t failed_case = check_ramps(&palette, &k_ramps[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static bool has_weathering_ramps(const tracer_ramps *ramps, const weathering_case *c)
{
	return (bool)(ramps->mud == c->mud && ramps->rust == c->rust && ramps->grey == c->grey);
}

static int check_weathering(const weathering_case *c)
{
	core_palette palette;
	OT_EXPECT_EQ_I64(load_ok(c->palette, &palette), 0);
	tracer_model model;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(tracer_model_load(FACTION_PAINT, (int32_t)strlen(FACTION_PAINT), &model, &line), OT_OK);
	core_str unknown_ramp = { .ptr = "", .len = 0 };
	tracer_ramps ramps = { .mud = NO_RAMP, .rust = NO_RAMP, .grey = NO_RAMP };
	OT_EXPECT_EQ_I64(tracer_ramps_init(&model, &palette, &ramps, &unknown_ramp), c->err);
	OT_EXPECT(core_str_eq(unknown_ramp, c->unknown_ramp));
	OT_EXPECT(has_weathering_ramps(&ramps, c));
	return 0;
}

static int test_weathering_needs_the_mud_rust_and_grey_ramps(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_weathering); i++) {
		const int64_t failed_case = check_weathering(&k_weathering[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_error_names_its_line),
	OT_TEST_CASE(test_reads_the_ramps_in_file_order),
	OT_TEST_CASE(test_master_is_transparent_then_every_ramp_s_shades),
	OT_TEST_CASE(test_loads_the_contract_example),
	OT_TEST_CASE(test_names_the_faction_ramp_and_each_faction),
	OT_TEST_CASE(test_keeps_each_faction_s_shades_for_repainting),
	OT_TEST_CASE(test_reads_a_faction_written_before_its_ramp),
	OT_TEST_CASE(test_holds_31_ramps),
	OT_TEST_CASE(test_rejects_a_32nd_ramp_past_256_colors),
	OT_TEST_CASE(test_holds_8_factions),
	OT_TEST_CASE(test_rejects_a_9th_faction),
	OT_TEST_CASE(test_an_error_leaves_the_palette_untouched),
	OT_TEST_CASE(test_a_model_uses_only_the_palette_s_ramps),
	OT_TEST_CASE(test_weathering_needs_the_mud_rust_and_grey_ramps),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
