import unittest

from tbl import (
    DECIMAL_SCALE,
    INT64_MAX,
    MAX_ITEMS,
    Fault,
    Kind,
    TblError,
    check_schema,
    named,
    only,
    parse,
    read_color,
    read_decimal,
    read_integer,
    read_name,
)

PARSE_ERRORS = [
    (b"[a]\n key = 1\n", Fault.SYNTAX, 2),
    (b"[a]\n[]\n", Fault.SYNTAX, 2),
    (b"[a]\n[b c d]\n", Fault.SYNTAX, 2),
    (b"[a]\n[B]\n", Fault.SYNTAX, 2),
    (b"[a]\n[b ]\n", Fault.SYNTAX, 2),
    (b"[a]\n[b\n", Fault.SYNTAX, 2),
    (b"[a]\n \n", Fault.SYNTAX, 2),
    (b"[a]\nk-y = 1\n", Fault.SYNTAX, 2),
    (b"[a]\nkey = \n", Fault.SYNTAX, 2),
    (b"[a]\nkey =  1\n", Fault.SYNTAX, 2),
    (b"[a]\nkey\t=\t1\n", Fault.SYNTAX, 2),
    (b"[a]\nkey = 1\t\n", Fault.SYNTAX, 2),
    (b"[a]\nkey = \x01\n", Fault.SYNTAX, 2),
    (b"[a]\nkey = \x7f\n", Fault.SYNTAX, 2),
    (b"[a]\nkey = 1\x00\n", Fault.NUL, 2),
    (b"[a]\r\nkey = 1\r\n", Fault.CR, 1),
    (b"[a]\nkey = 1\nx = 2\r\n", Fault.CR, 3),
    (b"[a]\rkey = 1", Fault.CR, 1),
    (b"key = 1\n", Fault.NO_SECTION, 1),
    (b"[ramp grey]\n[ramp mud]\n[ramp grey]\n", Fault.DUPLICATE_SECTION, 3),
    (b"[a]\n[a]\n", Fault.DUPLICATE_SECTION, 2),
    (b"[a]\nkey = 1\nkey = 2\n", Fault.DUPLICATE_KEY, 3),
]

VALUES = [
    (read_name, "light_tank_2", "light_tank_2"),
    (read_integer, "0", 0),
    (read_integer, "-17", -17),
    (read_integer, str(INT64_MAX), INT64_MAX),
    (read_integer, str(-INT64_MAX), -INT64_MAX),
    (read_decimal, "1", DECIMAL_SCALE),
    (read_decimal, "-1.15", -11500),
    (read_decimal, "0.0001", 1),
    (read_decimal, "0.0", 0),
    (read_decimal, "922337203685477.5807", INT64_MAX),
    (read_decimal, "-922337203685477.5807", -INT64_MAX),
    (read_color, "0e1621", 0x0E1621),
]

BAD_VALUES = [
    (read_name, "Light", Fault.VALUE),
    (read_name, "a-b", Fault.VALUE),
    (read_integer, "-0", Fault.VALUE),
    (read_integer, "01", Fault.VALUE),
    (read_integer, "+1", Fault.VALUE),
    (read_integer, "1.0", Fault.VALUE),
    (read_integer, "1x", Fault.VALUE),
    (read_integer, "0x", Fault.VALUE),
    (read_integer, "-", Fault.VALUE),
    (read_integer, str(INT64_MAX + 1), Fault.RANGE),
    (read_integer, str(-INT64_MAX - 1), Fault.RANGE),
    (read_integer, "99999999999999999999x", Fault.RANGE),
    (read_integer, "9" * len(str(INT64_MAX)) * len(str(INT64_MAX)), Fault.RANGE),
    (read_decimal, "1.00001", Fault.VALUE),
    (read_decimal, "-0.0", Fault.VALUE),
    (read_decimal, ".5", Fault.VALUE),
    (read_decimal, "1.", Fault.VALUE),
    (read_decimal, "+1", Fault.VALUE),
    (read_decimal, "00.5", Fault.VALUE),
    (read_decimal, "1.5x", Fault.VALUE),
    (read_decimal, "1x.5", Fault.VALUE),
    (read_decimal, "922337203685477.5808", Fault.RANGE),
    (read_decimal, "-922337203685477.5808", Fault.RANGE),
    (read_decimal, str(INT64_MAX // DECIMAL_SCALE) + ".9999", Fault.RANGE),
    (read_decimal, "99999999999999999999x", Fault.RANGE),
    (read_decimal, "99999999999999999999.12345", Fault.RANGE),
    (read_color, "0E1621", Fault.VALUE),
    (read_color, "0e162", Fault.VALUE),
    (read_color, "#0e1621", Fault.VALUE),
]

KINDS = {
    "sheet": Kind(named=False, required=frozenset({"cell"}), optional=frozenset({"note"})),
    "point": Kind(named=True, required=frozenset({"kind"})),
    "variant": Kind(named=True, any_key=True),
}

SCHEMA_ERRORS = [
    (b"[sheet]\ncell = 1\n[part x]\n", Fault.UNKNOWN_SECTION, 3),
    (b"[sheet x]\ncell = 1\n", Fault.SECTION_NAME, 1),
    (b"[sheet]\ncell = 1\n[point]\nkind = mount\n", Fault.SECTION_NAME, 3),
    (b"[sheet]\nnote = 1\n", Fault.MISSING_KEY, 1),
    (b"[sheet]\ncell = 1\nsize = 2\n", Fault.UNKNOWN_KEY, 3),
]


SHADES_LINE = 5
VALUE_LINE = 3
CELL = [56, 48]


class ParseTest(unittest.TestCase):
    def test_each_parse_error_names_its_line(self) -> None:
        for text, fault, line in PARSE_ERRORS:
            with self.subTest(text=text):
                with self.assertRaises(TblError) as caught:
                    parse(text)
                self.assertEqual((caught.exception.fault, caught.exception.line), (fault, line))

    def test_reads_sections_and_fields_with_their_lines(self) -> None:
        sections = parse(b"[palette]\nversion = 1\n\n[ramp grey]\nshades = 161718 2d3033")
        self.assertEqual(
            [(s.kind, s.name, s.line) for s in sections],
            [("palette", "", 1), ("ramp", "grey", SHADES_LINE - 1)],
        )
        self.assertEqual(sections[1].fields["shades"].value, "161718 2d3033")
        self.assertEqual(sections[1].fields["shades"].line, SHADES_LINE)

    def test_accepts_empty_text_and_bare_newlines(self) -> None:
        self.assertEqual(parse(b""), [])
        self.assertEqual(parse(b"\n\n\n"), [])

    def test_keeps_equals_brackets_and_utf8_inside_a_value(self) -> None:
        sections = parse("[a]\nk = b = [c] é\n[b]\nk = 1\n".encode())
        self.assertEqual(sections[0].fields["k"].value, "b = [c] é")
        self.assertEqual(sections[1].fields["k"].value, "1")


class ValueTest(unittest.TestCase):
    def test_reads_each_type(self) -> None:
        for read, text, value in VALUES:
            with self.subTest(text=text):
                self.assertEqual(read(text), value)

    def test_rejects_bad_values_with_the_field_s_line(self) -> None:
        for read, text, fault in BAD_VALUES:
            with self.subTest(text=text):
                section = parse(f"[a]\n\nk = {text}\n".encode())[0]
                with self.assertRaises(TblError) as caught:
                    section.value("k", read)
                self.assertEqual(
                    (caught.exception.fault, caught.exception.line), (fault, VALUE_LINE)
                )

    def test_reads_lists_of_an_exact_count(self) -> None:
        section = parse(b"[sheet]\ncell = 56 48\n")[0]
        self.assertEqual(section.values("cell", read_integer, len(CELL)), CELL)
        self.assertEqual(section.values("cell", read_integer), CELL)
        for count in (1, len(CELL) + 1):
            with self.assertRaises(TblError) as caught:
                section.values("cell", read_integer, count)
            self.assertEqual(caught.exception.fault, Fault.VALUE)

    def test_reads_1_to_32_items(self) -> None:
        full = parse(("[a]\nk = " + " ".join(["a"] * MAX_ITEMS)).encode())[0]
        self.assertEqual(full.values("k", read_name), ["a"] * MAX_ITEMS)
        over = parse(("[a]\nk = " + " ".join(["a"] * (MAX_ITEMS + 1))).encode())[0]
        with self.assertRaises(TblError) as caught:
            over.values("k", read_name)
        self.assertEqual(caught.exception.fault, Fault.VALUE)


class SchemaTest(unittest.TestCase):
    def test_accepts_known_sections_and_any_key_where_allowed(self) -> None:
        check_schema(
            parse(b"[sheet]\ncell = 1\n[point a]\nkind = mount\n[variant v]\nhull = idle\n"), KINDS
        )

    def test_rejects_each_schema_error_at_its_line(self) -> None:
        for text, fault, line in SCHEMA_ERRORS:
            with self.subTest(text=text):
                with self.assertRaises(TblError) as caught:
                    check_schema(parse(text), KINDS)
                self.assertEqual((caught.exception.fault, caught.exception.line), (fault, line))

    def test_finds_the_one_unnamed_section_and_the_named_ones(self) -> None:
        sections = parse(b"[sheet]\ncell = 1\n[point a]\nkind = mount\n[point b]\nkind = fire\n")
        self.assertEqual(only(sections, "sheet").fields["cell"].value, "1")
        self.assertEqual(list(named(sections, "point")), ["a", "b"])
        with self.assertRaises(TblError) as caught:
            only(sections, "item")
        self.assertEqual(caught.exception.fault, Fault.MISSING_SECTION)


if __name__ == "__main__":
    unittest.main()
