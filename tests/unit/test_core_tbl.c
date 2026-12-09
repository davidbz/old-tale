#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "core/ot_err.h"
#include "core/str.h"
#include "core/tbl.h"
#include "ot_test.h"

enum {
	SECTIONS = 4,
	FIELDS = 8,
	UNTOUCHED_LINE = 7,
	UNTOUCHED = 7,
	NO_FAILED_CASE = -1,
	LIST = 3,
	PAIR = 2,
};

typedef struct parsed {
	core_tbl_section sections[SECTIONS];
	core_tbl_field fields[FIELDS];
	core_tbl tbl;
	int32_t error_line;
} parsed;

typedef struct parse_case {
	const char *text;
	int32_t len;
	ot_err err;
	int32_t line;
} parse_case;

typedef struct number_case {
	const char *text;
	ot_err err;
	int64_t value;
} number_case;

typedef struct color_case {
	const char *text;
	ot_err err;
	uint32_t value;
} color_case;

static ot_err parse_len(const char *text, int32_t len, parsed *out)
{
	*out = (parsed){ .error_line = 0 };
	out->tbl = (core_tbl){
		.sections = out->sections,
		.section_capacity = SECTIONS,
		.fields = out->fields,
		.field_capacity = FIELDS,
	};
	return core_tbl_parse(text, len, &out->tbl, &out->error_line);
}

static core_str str(const char *text)
{
	return (core_str){ .ptr = text, .len = (int32_t)strlen(text) };
}

static const char k_nul_text[] = "[a]\nkey = 1\0\n";
static const char k_sections_text[] = "[palette]\n\n[ramp grey]\n";
static const char k_fields_text[] = "[a]\nx = 1\n[b]\nshades = 161718 2d3033";
static const char k_late_error_text[] = "[a]\nk = 1\n[b]\nbad\n";
static const char k_shared_key_text[] = "[a]\nkey = 1\n[b]\nkey = 2\n";

static const parse_case k_parse_errors[] = {
	{ "[a]\nkey=1\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey =1\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey = \n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nKey = 1\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey = 1 \n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n key = 1\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n[]\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n[b c d]\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n[B]\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n[b ]\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n[b\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\n \n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nk-y = 1\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey\t=\t1\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey = 1\t\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey = \x01\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ "[a]\nkey = \x7f\n", -1, OT_ERR_TBL_SYNTAX, 2 },
	{ k_nul_text, (int32_t)sizeof(k_nul_text) - 1, OT_ERR_TBL_NUL, 2 },
	{ "[a]\r\nkey = 1\r\n", -1, OT_ERR_TBL_CR, 1 },
	{ "[a]\nkey = 1\nx = 2\r\n", -1, OT_ERR_TBL_CR, 3 },
	{ "[a]\rkey = 1", -1, OT_ERR_TBL_CR, 1 },
	{ "key = 1\n", -1, OT_ERR_TBL_NO_SECTION, 1 },
	{ "[ramp grey]\n[ramp mud]\n[ramp grey]\n", -1, OT_ERR_TBL_DUPLICATE_SECTION, 3 },
	{ "[a]\nkey = 1\nkey = 2\n", -1, OT_ERR_TBL_DUPLICATE_KEY, 3 },
	{ "[a]\n[b]\n[c]\n[d]\n[e]\n", -1, OT_ERR_TBL_FULL, 5 },
	{ "[a]\na = 1\nb = 1\nc = 1\nd = 1\ne = 1\nf = 1\ng = 1\nh = 1\ni = 1\n", -1, OT_ERR_TBL_FULL, 10 },
};

static const number_case k_ints[] = {
	{ "0", OT_OK, 0 },
	{ "-42", OT_OK, -42 },
	{ "9223372036854775807", OT_OK, INT64_MAX },
	{ "9223372036854775808", OT_ERR_TBL_RANGE, 0 },
	{ "-9223372036854775807", OT_OK, -INT64_MAX },
	{ "-9223372036854775808", OT_ERR_TBL_RANGE, 0 },
	{ "", OT_ERR_TBL_VALUE, 0 },
	{ "-", OT_ERR_TBL_VALUE, 0 },
	{ "-0", OT_ERR_TBL_VALUE, 0 },
	{ "01", OT_ERR_TBL_VALUE, 0 },
	{ "1.5", OT_ERR_TBL_VALUE, 0 },
	{ "+1", OT_ERR_TBL_VALUE, 0 },
	{ "1 ", OT_ERR_TBL_VALUE, 0 },
	{ "x", OT_ERR_TBL_VALUE, 0 },
};

static const number_case k_decimals[] = {
	{ "4.6", OT_OK, 46000 },
	{ "-1.15", OT_OK, -11500 },
	{ "-0.0005", OT_OK, -5 },
	{ "1", OT_OK, 10000 },
	{ "0.50", OT_OK, 5000 },
	{ "922337203685477", OT_OK, 9223372036854770000 },
	{ "922337203685478", OT_ERR_TBL_RANGE, 0 },
	{ "922337203685477.5807", OT_OK, INT64_MAX },
	{ "922337203685477.5808", OT_ERR_TBL_RANGE, 0 },
	{ "922337203685477.9999", OT_ERR_TBL_RANGE, 0 },
	{ "-922337203685477.5807", OT_OK, -INT64_MAX },
	{ "-922337203685477.5808", OT_ERR_TBL_RANGE, 0 },
	{ "0.5", OT_OK, 5000 },
	{ "00.5", OT_ERR_TBL_VALUE, 0 },
	{ "-0.0000", OT_ERR_TBL_VALUE, 0 },
	{ "", OT_ERR_TBL_VALUE, 0 },
	{ "1.", OT_ERR_TBL_VALUE, 0 },
	{ ".5", OT_ERR_TBL_VALUE, 0 },
	{ "+1", OT_ERR_TBL_VALUE, 0 },
	{ "01.5", OT_ERR_TBL_VALUE, 0 },
	{ "1.23456", OT_ERR_TBL_VALUE, 0 },
	{ "-0", OT_ERR_TBL_VALUE, 0 },
	{ "-0.0", OT_ERR_TBL_VALUE, 0 },
	{ "1.2.3", OT_ERR_TBL_VALUE, 0 },
	{ "1.x", OT_ERR_TBL_VALUE, 0 },
	{ "1e3", OT_ERR_TBL_VALUE, 0 },
};

static const color_case k_colors[] = {
	{ "161718", OT_OK, 0x161718 },
	{ "ff8c1a", OT_OK, 0xff8c1a },
	{ "000000", OT_OK, 0 },
	{ "16171", OT_ERR_TBL_VALUE, 0 },
	{ "1617181", OT_ERR_TBL_VALUE, 0 },
	{ "FF8C1A", OT_ERR_TBL_VALUE, 0 },
	{ "#16171", OT_ERR_TBL_VALUE, 0 },
	{ "gg0000", OT_ERR_TBL_VALUE, 0 },
};

static const char *const k_bad_lists[] = { "1 2", "1 2 3 4", "1  2 3", " 1 2 3", "1 2 3 ", "1 2 x" };
static const int64_t k_decimal_list[LIST] = { 46000, -24000, 0 };
static const int64_t k_int_list[LIST] = { 56, -14, 0 };
static const uint32_t k_color_list[LIST] = { 0x161718, 0xff8c1a, 0 };
static const char *const k_bad_names[] = { "", "Light", "a b", "a-b" };

static int parse_text(const char *text, parsed *out)
{
	OT_EXPECT_EQ_I64(parse_len(text, (int32_t)strlen(text), out), OT_OK);
	return 0;
}

static bool section_is(const core_tbl_section *section, const char *kind, const char *name)
{
	return (bool)(core_str_eq(section->kind, kind) && core_str_eq(section->name, name));
}

static bool field_is(const core_tbl_field *field, const char *key, const char *value)
{
	return (bool)(core_str_eq(field->key, key) && core_str_eq(field->value, value));
}

static int check_parse_error(const parse_case *c)
{
	const int32_t len = c->len < 0 ? (int32_t)strlen(c->text) : c->len;
	parsed p;
	OT_EXPECT_EQ_I64(parse_len(c->text, len, &p), c->err);
	OT_EXPECT_EQ_I64(p.error_line, c->line);
	return 0;
}

static int test_each_parse_error_names_its_line(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_parse_errors); i++) {
		const int64_t failed_case = check_parse_error(&k_parse_errors[i]) == 0 ? -1 : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, -1);
	}
	return 0;
}

static int test_an_error_leaves_the_table_empty(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_len(k_late_error_text, (int32_t)sizeof(k_late_error_text) - 1, &p), OT_ERR_TBL_SYNTAX);
	OT_EXPECT_EQ_I64(p.tbl.section_count, 0);
	OT_EXPECT_EQ_I64(p.tbl.field_count, 0);
	OT_EXPECT_EQ_I64(p.error_line, 4);
	return 0;
}

static int test_success_leaves_error_line_untouched(void)
{
	parsed p;
	p.error_line = UNTOUCHED_LINE;
	p.tbl = (core_tbl){
		.sections = p.sections,
		.section_capacity = SECTIONS,
		.fields = p.fields,
		.field_capacity = FIELDS,
	};
	OT_EXPECT_EQ_I64(core_tbl_parse(k_sections_text, (int32_t)strlen(k_sections_text), &p.tbl, &p.error_line), OT_OK);
	OT_EXPECT_EQ_I64(p.error_line, UNTOUCHED_LINE);
	return 0;
}

static int test_accepts_a_last_line_without_newline(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_text("[a]\nkey = 1", &p), 0);
	OT_EXPECT(field_is(&p.fields[0], "key", "1"));
	return 0;
}

static int test_accepts_only_newlines(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_text("\n\n\n", &p), 0);
	OT_EXPECT_EQ_I64(p.tbl.section_count, 0);
	return 0;
}

static int test_keeps_equals_and_brackets_inside_a_value(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_text("[a]\nk = b = [c]\n", &p), 0);
	OT_EXPECT(field_is(&p.fields[0], "k", "b = [c]"));
	return 0;
}

static int test_reads_section_kinds_and_names(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_text(k_sections_text, &p), 0);
	OT_EXPECT_EQ_I64(p.tbl.section_count, 2);
	OT_EXPECT(section_is(&p.sections[0], "palette", ""));
	OT_EXPECT(section_is(&p.sections[1], "ramp", "grey"));
	OT_EXPECT_EQ_I64(p.sections[1].line, 3);
	return 0;
}

static int test_reads_fields_into_their_section(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_text(k_fields_text, &p), 0);
	const core_tbl_section *second = &p.sections[1];
	OT_EXPECT_EQ_I64(second->first_field, 1);
	OT_EXPECT_EQ_I64(second->field_count, 1);
	OT_EXPECT(field_is(&p.fields[1], "shades", "161718 2d3033"));
	OT_EXPECT_EQ_I64(p.fields[1].line, 4);
	return 0;
}

static int test_allows_one_key_in_two_sections(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_text(k_shared_key_text, &p), 0);
	OT_EXPECT_EQ_I64(p.tbl.field_count, 2);
	return 0;
}

static int test_accepts_empty_text(void)
{
	parsed p;
	OT_EXPECT_EQ_I64(parse_len("", 0, &p), OT_OK);
	OT_EXPECT_EQ_I64(p.tbl.section_count, 0);
	return 0;
}

static int test_checks_names(void)
{
	OT_EXPECT_EQ_I64(core_tbl_check_name(str("light_tank_2")), OT_OK);
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_names); i++) {
		OT_EXPECT_EQ_I64(core_tbl_check_name(str(k_bad_names[i])), OT_ERR_TBL_VALUE);
	}
	return 0;
}

static int check_number(const number_case *c, ot_err (*read)(core_str, int64_t *))
{
	int64_t value = UNTOUCHED;
	OT_EXPECT_EQ_I64(read(str(c->text), &value), c->err);
	OT_EXPECT_EQ_I64(value, c->err == OT_OK ? c->value : UNTOUCHED);
	return 0;
}

static int test_reads_integers(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_ints); i++) {
		const int64_t failed_case = check_number(&k_ints[i], core_tbl_int) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static int test_reads_decimals_scaled_by_ten_thousand(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_decimals); i++) {
		const int64_t failed_case = check_number(&k_decimals[i], core_tbl_decimal) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static int check_color(const color_case *c)
{
	uint32_t value = UNTOUCHED;
	OT_EXPECT_EQ_I64(core_tbl_color(str(c->text), &value), c->err);
	OT_EXPECT_EQ_I64(value, c->err == OT_OK ? c->value : UNTOUCHED);
	return 0;
}

static int test_reads_colors(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_colors); i++) {
		const int64_t failed_case = check_color(&k_colors[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static int test_reads_a_list_of_decimals(void)
{
	int64_t numbers[LIST] = { 0 };
	OT_EXPECT_EQ_I64(core_tbl_decimals(str("4.6 -2.4 0"), numbers, LIST), OT_OK);
	OT_EXPECT(memcmp(numbers, k_decimal_list, sizeof(numbers)) == 0);
	return 0;
}

static int test_reads_a_list_of_integers(void)
{
	int64_t numbers[LIST] = { 0 };
	OT_EXPECT_EQ_I64(core_tbl_ints(str("56 -14 0"), numbers, LIST), OT_OK);
	OT_EXPECT(memcmp(numbers, k_int_list, sizeof(numbers)) == 0);
	return 0;
}

static int test_reads_a_list_of_colors(void)
{
	uint32_t colors[LIST] = { 0 };
	OT_EXPECT_EQ_I64(core_tbl_colors(str("161718 ff8c1a 000000"), colors, LIST), OT_OK);
	OT_EXPECT(memcmp(colors, k_color_list, sizeof(colors)) == 0);
	return 0;
}

static int check_bad_list(const char *text)
{
	int64_t numbers[LIST] = { UNTOUCHED, UNTOUCHED, UNTOUCHED };
	uint32_t colors[LIST] = { UNTOUCHED, UNTOUCHED, UNTOUCHED };
	OT_EXPECT_EQ_I64(core_tbl_decimals(str(text), numbers, LIST), OT_ERR_TBL_VALUE);
	OT_EXPECT_EQ_I64(core_tbl_ints(str(text), numbers, LIST), OT_ERR_TBL_VALUE);
	OT_EXPECT_EQ_I64(numbers[0], UNTOUCHED);
	OT_EXPECT_EQ_I64(core_tbl_colors(str(text), colors, LIST), OT_ERR_TBL_VALUE);
	OT_EXPECT_EQ_I64(colors[0], UNTOUCHED);
	return 0;
}

static int test_a_list_reports_an_item_out_of_range(void)
{
	int64_t numbers[PAIR] = { UNTOUCHED, UNTOUCHED };
	OT_EXPECT_EQ_I64(core_tbl_ints(str("1 99999999999999999999"), numbers, PAIR), OT_ERR_TBL_RANGE);
	OT_EXPECT_EQ_I64(numbers[0], UNTOUCHED);
	return 0;
}

static int test_reads_a_list_of_one(void)
{
	int64_t number = UNTOUCHED;
	OT_EXPECT_EQ_I64(core_tbl_ints(str("3"), &number, 1), OT_OK);
	OT_EXPECT_EQ_I64(number, LIST);
	OT_EXPECT_EQ_I64(core_tbl_ints(str(""), &number, 1), OT_ERR_TBL_VALUE);
	return 0;
}

static int test_reads_a_list_of_names(void)
{
	core_str names[LIST] = { 0 };
	OT_EXPECT_EQ_I64(core_tbl_names(str("idle move fire_2"), names, LIST), OT_OK);
	OT_EXPECT(core_str_eq(names[0], "idle") && core_str_eq(names[2], "fire_2"));
	return 0;
}

static int test_a_list_of_names_rejects_a_bad_name(void)
{
	core_str names[LIST] = { str("kept"), str("kept"), str("kept") };
	OT_EXPECT_EQ_I64(core_tbl_names(str("idle Move fire"), names, LIST), OT_ERR_TBL_VALUE);
	OT_EXPECT_EQ_I64(core_tbl_names(str("idle  fire"), names, LIST), OT_ERR_TBL_VALUE);
	OT_EXPECT(core_str_eq(names[0], "kept"));
	return 0;
}

#define EIGHT_ITEMS "a a a a a a a a"
#define MAX_ITEMS EIGHT_ITEMS " " EIGHT_ITEMS " " EIGHT_ITEMS " " EIGHT_ITEMS

static int test_counts_a_list(void)
{
	int32_t count = UNTOUCHED;
	OT_EXPECT_EQ_I64(core_tbl_list_count(str("40 60"), &count), OT_OK);
	OT_EXPECT_EQ_I64(count, PAIR);
	OT_EXPECT_EQ_I64(core_tbl_list_count(str(MAX_ITEMS), &count), OT_OK);
	OT_EXPECT_EQ_I64(count, CORE_TBL_MAX_ITEMS);
	return 0;
}

static int test_a_list_count_stops_at_the_limit(void)
{
	int32_t count = UNTOUCHED;
	OT_EXPECT_EQ_I64(core_tbl_list_count(str(MAX_ITEMS " a"), &count), OT_ERR_TBL_VALUE);
	OT_EXPECT_EQ_I64(count, UNTOUCHED);
	return 0;
}

static int test_rejects_a_list_of_the_wrong_shape(void)
{
	for (size_t i = 0; i < OT_TEST_COUNT(k_bad_lists); i++) {
		const int64_t failed_case = check_bad_list(k_bad_lists[i]) == 0 ? NO_FAILED_CASE : (int64_t)i;
		OT_EXPECT_EQ_I64(failed_case, NO_FAILED_CASE);
	}
	return 0;
}

static const ot_test_case k_tests[] = {
	OT_TEST_CASE(test_each_parse_error_names_its_line),
	OT_TEST_CASE(test_an_error_leaves_the_table_empty),
	OT_TEST_CASE(test_success_leaves_error_line_untouched),
	OT_TEST_CASE(test_accepts_a_last_line_without_newline),
	OT_TEST_CASE(test_accepts_only_newlines),
	OT_TEST_CASE(test_keeps_equals_and_brackets_inside_a_value),
	OT_TEST_CASE(test_reads_section_kinds_and_names),
	OT_TEST_CASE(test_reads_fields_into_their_section),
	OT_TEST_CASE(test_allows_one_key_in_two_sections),
	OT_TEST_CASE(test_accepts_empty_text),
	OT_TEST_CASE(test_checks_names),
	OT_TEST_CASE(test_reads_integers),
	OT_TEST_CASE(test_reads_decimals_scaled_by_ten_thousand),
	OT_TEST_CASE(test_reads_colors),
	OT_TEST_CASE(test_reads_a_list_of_decimals),
	OT_TEST_CASE(test_reads_a_list_of_integers),
	OT_TEST_CASE(test_reads_a_list_of_colors),
	OT_TEST_CASE(test_rejects_a_list_of_the_wrong_shape),
	OT_TEST_CASE(test_a_list_reports_an_item_out_of_range),
	OT_TEST_CASE(test_reads_a_list_of_one),
	OT_TEST_CASE(test_reads_a_list_of_names),
	OT_TEST_CASE(test_a_list_of_names_rejects_a_bad_name),
	OT_TEST_CASE(test_counts_a_list),
	OT_TEST_CASE(test_a_list_count_stops_at_the_limit),
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
