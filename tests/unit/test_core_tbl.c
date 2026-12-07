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
};

int main(void)
{
	return ot_test_run(k_tests, OT_TEST_COUNT(k_tests));
}
