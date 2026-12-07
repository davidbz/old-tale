"""A strict reader of the text-table format of docs/decisions/0007-one-text-table-format.md."""

import re
from collections.abc import Callable, Mapping
from dataclasses import dataclass
from enum import Enum

NAME = re.compile(r"[a-z0-9_]+")
FIELD = re.compile(r"([a-z0-9_]+) = ([^ ](?:.*[^ ])?)")
DIGITS = frozenset("0123456789")
DECIMAL_BASE = 10
DECIMAL_DIGITS = 4
COLOR = re.compile(r"[0-9a-f]{6}")
DECIMAL_SCALE = DECIMAL_BASE**DECIMAL_DIGITS
INT64_MAX = 2**63 - 1
MAX_ITEMS = 32
HEX = 16
FIRST_PRINTABLE = 0x20
DELETE = 0x7F
NUL = 0
CR = 0x0D
WHOLE_FILE = 0


class Fault(Enum):
    SYNTAX = "is not a section header or a key = value field"
    NUL = "has a NUL byte"
    CR = "has a carriage return"
    NO_SECTION = "has a field before the first section"
    DUPLICATE_SECTION = "repeats a section"
    DUPLICATE_KEY = "repeats a key of its section"
    VALUE = "has a value of the wrong type"
    RANGE = f"has a number outside -{INT64_MAX} to {INT64_MAX}"
    UNKNOWN_SECTION = "has a section kind the file can't have"
    SECTION_NAME = "has a section name where none belongs, or lacks one"
    MISSING_SECTION = "lacks a section the file needs"
    UNKNOWN_KEY = "has a key its section can't have"
    MISSING_KEY = "lacks a key its section needs"


class TblError(ValueError):
    def __init__(self, fault: Fault, line: int = WHOLE_FILE) -> None:
        super().__init__(f"line {line} {fault.value}" if line else f"the file {fault.value}")
        self.fault = fault
        self.line = line


class BadValueError(ValueError):
    def __init__(self, fault: Fault) -> None:
        super().__init__(fault.value)
        self.fault = fault


@dataclass(frozen=True)
class Field:
    value: str
    line: int


@dataclass(frozen=True)
class Section:
    kind: str
    name: str
    line: int
    fields: dict[str, Field]

    def values[T](self, key: str, read: Callable[[str], T], count: int | None = None) -> list[T]:
        field = self.fields[key]
        items = field.value.split(" ")
        if len(items) > MAX_ITEMS or (count is not None and len(items) != count):
            raise TblError(Fault.VALUE, field.line)
        try:
            return [read(item) for item in items]
        except BadValueError as error:
            raise TblError(error.fault, field.line) from error

    def value[T](self, key: str, read: Callable[[str], T]) -> T:
        return self.values(key, read, 1)[0]


@dataclass(frozen=True)
class Kind:
    named: bool
    required: frozenset[str] = frozenset()
    optional: frozenset[str] = frozenset()
    any_key: bool = False


def read_name(text: str) -> str:
    if not NAME.fullmatch(text):
        raise BadValueError(Fault.VALUE)
    return text


def magnitude(digits: str, limit: int) -> int:
    if not digits or (len(digits) > 1 and digits[0] == "0"):
        raise BadValueError(Fault.VALUE)
    value = 0
    for digit in digits:
        if digit not in DIGITS:
            raise BadValueError(Fault.VALUE)
        value = value * DECIMAL_BASE + int(digit)
        if value > limit:
            raise BadValueError(Fault.RANGE)
    return value


def signed(negative: bool, value: int) -> int:
    if negative and value == 0:
        raise BadValueError(Fault.VALUE)
    return -value if negative else value


def read_integer(text: str) -> int:
    digits = text.removeprefix("-")
    return signed(digits != text, magnitude(digits, INT64_MAX))


def read_decimal(text: str) -> int:
    unsigned = text.removeprefix("-")
    whole, dot, fraction = unsigned.partition(".")
    value = magnitude(whole, INT64_MAX // DECIMAL_SCALE) * DECIMAL_SCALE
    if dot:
        if not 0 < len(fraction) <= DECIMAL_DIGITS or not DIGITS.issuperset(fraction):
            raise BadValueError(Fault.VALUE)
        value += int(fraction.ljust(DECIMAL_DIGITS, "0"))
    if value > INT64_MAX:
        raise BadValueError(Fault.RANGE)
    return signed(unsigned != text, value)


def read_color(text: str) -> int:
    if not COLOR.fullmatch(text):
        raise BadValueError(Fault.VALUE)
    return int(text, HEX)


def check_bytes(line: bytes, number: int) -> None:
    if NUL in line:
        raise TblError(Fault.NUL, number)
    if CR in line:
        raise TblError(Fault.CR, number)
    if any(byte < FIRST_PRINTABLE or byte == DELETE for byte in line):
        raise TblError(Fault.SYNTAX, number)


def header(line: str, number: int) -> Section:
    kind, space, name = line[1:-1].partition(" ")
    if not line.endswith("]") or not NAME.fullmatch(kind) or (space and not NAME.fullmatch(name)):
        raise TblError(Fault.SYNTAX, number)
    return Section(kind, name, number, {})


def parse(data: bytes) -> list[Section]:
    sections: list[Section] = []
    for number, raw in enumerate(data.split(b"\n"), start=1):
        check_bytes(raw, number)
        line = raw.decode("utf-8", errors="surrogateescape")
        if not line:
            continue
        if line.startswith("["):
            section = header(line, number)
            if any((s.kind, s.name) == (section.kind, section.name) for s in sections):
                raise TblError(Fault.DUPLICATE_SECTION, number)
            sections.append(section)
            continue
        match = FIELD.fullmatch(line)
        if not match:
            raise TblError(Fault.SYNTAX, number)
        if not sections:
            raise TblError(Fault.NO_SECTION, number)
        fields = sections[-1].fields
        if match[1] in fields:
            raise TblError(Fault.DUPLICATE_KEY, number)
        fields[match[1]] = Field(match[2], number)
    return sections


def check_schema(sections: list[Section], kinds: Mapping[str, Kind]) -> None:
    for section in sections:
        kind = kinds.get(section.kind)
        if kind is None:
            raise TblError(Fault.UNKNOWN_SECTION, section.line)
        if bool(section.name) != kind.named:
            raise TblError(Fault.SECTION_NAME, section.line)
        if not kind.required <= section.fields.keys():
            raise TblError(Fault.MISSING_KEY, section.line)
        for key, field in section.fields.items():
            if not kind.any_key and key not in kind.required | kind.optional:
                raise TblError(Fault.UNKNOWN_KEY, field.line)


def only(sections: list[Section], kind: str) -> Section:
    found = [section for section in sections if section.kind == kind]
    if not found:
        raise TblError(Fault.MISSING_SECTION)
    return found[0]


def named(sections: list[Section], kind: str) -> dict[str, Section]:
    return {section.name: section for section in sections if section.kind == kind}
