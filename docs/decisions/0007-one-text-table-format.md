# 0007: One text-table format for data, models, the palette, and sprite metadata

- **Status:** accepted
- **Date (UTC):** 2026-12-07
- **Source:** `docs/BRIEF.md` §4.4 and §13, `docs/design/M01-asset-pipeline.md` (open question 1, confirmed by the owner)

## Context

§13 settles the format of data tables: plain text, named sections, `key = value` fields, and a strict parser. §4.4 asks for sprite metadata in "JSON or binary". M1 adds three more files that C code reads: asset models, the master palette, and sprite-sheet metadata. Each parser of outside input needs a fuzz target and error tests (§9.2, §9.5).

## Decision

Every text file that our C code reads uses the §13 format, and one parser reads it all: `core_tbl` in `src/core/tbl.h`.

- **Lines.** A file is a list of lines, separated by LF. An empty line is skipped. A carriage return, a NUL byte, and any other line are errors.
- **Sections.** `[kind]` or `[kind name]`. A kind and a name use `a` to `z`, `0` to `9`, and `_`. The same kind and name twice is an error.
- **Fields.** `key = value`, with exactly one space on each side of `=`. The value is not empty and doesn't start or end with a space. A field before the first section is an error, and so is a key that appears twice in one section.
- **Values.** The consumer reads each value with a typed getter: a name, an integer, a decimal, a list of decimals, a color, or a list of colors. A decimal has at most 4 fraction digits and is read as an integer times 10⁴, so it parses to the same number on every platform. A color is 6 lowercase hex digits. List items are separated by one space, and the count must match exactly.
- **No allocation.** The parser fills two arrays the caller passes in, sections and fields. Every key and value is a view into the caller's text. A full array is an error.
- **Every error is its own `ot_err`**, and a parse error gives its line number.
- **The consumer owns the schema.** It rejects an unknown section kind, an unknown key, or a missing key.
- `.gitattributes` keeps `*.tbl`, `*.model`, and `*.sheet` files at LF on every OS.

§4.4 now reads "text-table metadata (§13)" instead of "JSON or binary".

## Consequences

- One parser carries one set of error tests, `tests/unit/test_core_tbl.c`, and one fuzz target, `tests/fuzz/tbl_fuzz.c`, which lands in the PR after this ADR. Each loader on top of it, such as the model loader in M1, tests only its own schema.
- Red Alert 2 kept its art metadata in `art.ini`, a format of the same kind, so the format is proven for this job.
- The format has no comments. A later need for comments changes this ADR and the parser in one PR.
- The gallery's Python reader, `tools/assets/tbl.py`, is a second reader of the same format. It follows these rules and has its own error tests.
