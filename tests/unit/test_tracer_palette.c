#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/ot_err.h"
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
	TWO_RAMP_COUNT = 2,
	MUD_FIRST_COLOR = TRACER_FIRST_RAMP_COLOR + TRACER_SHADES,
};

typedef struct load_case {
	const char *text;
	ot_err err;
	int32_t line;
} load_case;

static const load_case k_errors[] = {
	{ TWO_RAMPS "[colour red]\n", OT_ERR_PALETTE_UNKNOWN_SECTION, AFTER_TWO_RAMPS_LINE },
	{ "[palette main]\nversion = 1\n", OT_ERR_PALETTE_SECTION_NAME, PALETTE_LINE },
	{ HEAD "[ramp]\nshades = " GREY_SHADES "\n", OT_ERR_PALETTE_SECTION_NAME, AFTER_HEAD_LINE },
	{ HEAD "colour = red\n", OT_ERR_PALETTE_UNKNOWN_KEY, AFTER_HEAD_LINE },
	{ HEAD "[ramp grey]\nshade = 161718\n", OT_ERR_PALETTE_UNKNOWN_KEY, GREY_SHADES_LINE },
	{ "[palette]\n" GREY, OT_ERR_PALETTE_MISSING_KEY, PALETTE_LINE },
	{ HEAD "[ramp grey]\n", OT_ERR_PALETTE_MISSING_KEY, AFTER_HEAD_LINE },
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
static const uint32_t k_mud[] = { 0x171412, 0x2e2822, 0x453c32, 0x5d4f42, 0x746352, 0x8c7761, 0xa18a74, 0xb19e8b };

static ot_err load(const char *text, tracer_palette *palette, int32_t *line)
{
	return tracer_palette_load(text, (int32_t)strlen(text), palette, line);
}

static int load_ok(const char *text, tracer_palette *palette)
{
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(text, palette, &line), OT_OK);
	OT_EXPECT_EQ_I64(line, UNTOUCHED_LINE);
	return 0;
}

static int check_error(const load_case *c)
{
	tracer_palette palette;
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(c->text, &palette, &line), c->err);
	OT_EXPECT_EQ_I64(line, c->line);
	return 0;
}

static bool same_shades(const uint32_t *a, const uint32_t *b)
{
	return (bool)(memcmp(a, b, sizeof(uint32_t) * TRACER_SHADES) == 0);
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

static int write_ramps(char *text, int32_t ramps)
{
	int len = snprintf(text, FULL_TEXT, "%s", HEAD);
	uint32_t color = 1;
	for (int32_t i = 0; i < ramps && len > 0 && len < FULL_TEXT; i++) {
		len += snprintf(text + len, (size_t)(FULL_TEXT - len), "[ramp r%d]\nshades =", (int)i);
		for (int32_t s = 0; s < TRACER_SHADES && len > 0 && len < FULL_TEXT; s++) {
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
	tracer_palette palette;
	OT_EXPECT_EQ_I64(load_ok(TWO_RAMPS, &palette), 0);
	OT_EXPECT_EQ_I64(palette.ramp_count, TWO_RAMP_COUNT);
	OT_EXPECT(core_str_eq(palette.ramp_name[0], "grey"));
	OT_EXPECT(core_str_eq(palette.ramp_name[1], "mud"));
	return 0;
}

static int test_master_is_transparent_then_every_ramp_s_shades(void)
{
	tracer_palette palette;
	OT_EXPECT_EQ_I64(load_ok(TWO_RAMPS, &palette), 0);
	OT_EXPECT_EQ_I64(palette.color_count, TRACER_FIRST_RAMP_COLOR + (TWO_RAMP_COUNT * TRACER_SHADES));
	OT_EXPECT_EQ_I64(palette.color[TRACER_TRANSPARENT], 0);
	OT_EXPECT(same_shades(&palette.color[TRACER_FIRST_RAMP_COLOR], k_grey));
	OT_EXPECT(same_shades(&palette.color[MUD_FIRST_COLOR], k_mud));
	return 0;
}

static int test_holds_31_ramps(void)
{
	char text[FULL_TEXT];
	OT_EXPECT_EQ_I64(write_ramps(text, TRACER_MAX_RAMPS), 0);
	tracer_palette palette;
	OT_EXPECT_EQ_I64(load_ok(text, &palette), 0);
	OT_EXPECT_EQ_I64(palette.ramp_count, TRACER_MAX_RAMPS);
	OT_EXPECT(palette.color_count <= TRACER_MAX_COLORS);
	return 0;
}

static int test_rejects_a_32nd_ramp_past_256_colors(void)
{
	char text[FULL_TEXT];
	OT_EXPECT_EQ_I64(write_ramps(text, TRACER_MAX_RAMPS + 1), 0);
	const load_case past = { text, OT_ERR_PALETTE_FULL, 1 + (SECTION_LINES * (1 + TRACER_MAX_RAMPS)) };
	return check_error(&past);
}

static int test_an_error_leaves_the_palette_untouched(void)
{
	tracer_palette palette;
	memset(&palette, UNTOUCHED_BYTE, sizeof(palette));
	int32_t line = UNTOUCHED_LINE;
	OT_EXPECT_EQ_I64(load(HEAD GREY MUD_WITH_GREY, &palette, &line), OT_ERR_PALETTE_COLOR);
	OT_EXPECT(is_untouched(&palette, sizeof(palette)));
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_error_names_its_line),
	OT_TEST_CASE(test_reads_the_ramps_in_file_order),
	OT_TEST_CASE(test_master_is_transparent_then_every_ramp_s_shades),
	OT_TEST_CASE(test_holds_31_ramps),
	OT_TEST_CASE(test_rejects_a_32nd_ramp_past_256_colors),
	OT_TEST_CASE(test_an_error_leaves_the_palette_untouched),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
