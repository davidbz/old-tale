"""Reads the master palette, and checks a sprite sheet's PNG against it (docs/asset-formats.md)."""

import base64
import struct
import zlib
from collections.abc import Mapping
from dataclasses import dataclass
from enum import Enum, IntEnum
from pathlib import Path

from tbl import (
    Kind,
    Section,
    TblError,
    check_schema,
    named,
    only,
    parse,
    read_color,
    read_integer,
    read_name,
)

FORMAT_VERSION = 1
SHADES = 8
TRANSPARENT = "000000"
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
PNG_CHUNK = struct.Struct(">I4s")
PNG_CRC = struct.Struct(">I")
PNG_HEADER = struct.Struct(">IIBBBBB")
BIT_DEPTH = 8
INDEXED_COLOR = 3
DEFLATE = 0
ADAPTIVE_FILTERS = 0
NOT_INTERLACED = 0
IHDR, PLTE, TRNS, IDAT, IEND = b"IHDR", b"PLTE", b"tRNS", b"IDAT", b"IEND"
COLOR_SPACE_CHUNKS = frozenset({b"gAMA", b"sRGB", b"iCCP", b"cHRM"})
CLEAR = 0
OPAQUE = 255
BYTE = 0xFF
SHADOW_INDICES = 2

PALETTE_KINDS = {
    "palette": Kind(named=False, required=frozenset({"version"})),
    "ramp": Kind(named=True, optional=frozenset({"shades", "faction"})),
    "faction": Kind(named=True, required=frozenset({"shades"})),
}


class Problem(Enum):
    VERSION = f"has a version other than {FORMAT_VERSION}"
    RAMP = "needs either shades or a faction"
    FACTION = "needs exactly one ramp with a faction key"
    COLOR = "repeats a color or uses the transparent one"
    UNKNOWN = "names something its file doesn't define"
    PNG = "is not a whole PNG with correct CRCs that ends at IEND"
    PNG_FORMAT = "is not an 8-bit indexed, non-interlaced PNG of its sheet's size"
    PNG_COLORS = "has a PLTE, tRNS, or color space other than the master palette's"
    PNG_INDEX = "has a pixel index that its palette or shadow sheet doesn't have"


class Filter(IntEnum):
    NONE = 0
    SUB = 1
    UP = 2
    AVERAGE = 3
    PAETH = 4


class SpriteError(ValueError):
    def __init__(self, problem: Problem, subject: object) -> None:
        super().__init__(f"{subject} {problem.value}")
        self.problem = problem


def lookup[T](things: Mapping[str, T], name: str, subject: str) -> T:
    if name not in things:
        raise SpriteError(Problem.UNKNOWN, f"{subject}: {name}")
    return things[name]


def require(ok: bool, problem: Problem, subject: object) -> None:
    if not ok:
        raise SpriteError(problem, subject)


def read_table(path: Path, kinds: Mapping[str, Kind], kind: str) -> list[Section]:
    try:
        sections = parse(path.read_bytes())
        check_schema(sections, kinds)
        version = only(sections, kind).value("version", read_integer)
    except TblError as error:
        error.add_note(str(path))
        raise
    require(version == FORMAT_VERSION, Problem.VERSION, path)
    return sections


def hex_colors(section: Section) -> list[str]:
    return [f"{color:06x}" for color in section.values("shades", read_color, SHADES)]


@dataclass(frozen=True)
class Palette:
    ramps: dict[str, list[str]]
    factions: dict[str, list[str]]
    faction: str

    def master(self) -> list[str]:
        return [TRANSPARENT, *(color for shades in self.ramps.values() for color in shades)]


def read_palette(path: Path) -> Palette:
    sections = read_table(path, PALETTE_KINDS, "palette")
    listed = [TRANSPARENT, *(c for s in sections if "shades" in s.fields for c in hex_colors(s))]
    require(len(set(listed)) == len(listed), Problem.COLOR, path)
    factions = {name: hex_colors(section) for name, section in named(sections, "faction").items()}
    ramps = named(sections, "ramp")
    for name, section in ramps.items():
        require(len(section.fields) == 1, Problem.RAMP, f"{path}: ramp {name}")
    painted = [name for name, section in ramps.items() if "faction" in section.fields]
    require(len(painted) == 1, Problem.FACTION, path)
    faction = ramps[painted[0]].value("faction", read_name)
    shades = lookup(factions, faction, f"{path}: ramp {painted[0]}")
    colors = {
        name: shades if name in painted else hex_colors(section) for name, section in ramps.items()
    }
    return Palette(colors, factions, faction)


def png_chunks(data: bytes, path: Path) -> dict[bytes, list[bytes]]:
    require(data.startswith(PNG_SIGNATURE), Problem.PNG, path)
    chunks: dict[bytes, list[bytes]] = {}
    kinds: list[bytes] = []
    at = len(PNG_SIGNATURE)
    while at < len(data):
        start = at + PNG_CHUNK.size
        require(start <= len(data), Problem.PNG, path)
        length, kind = PNG_CHUNK.unpack_from(data, at)
        at = start + length + PNG_CRC.size
        require(at <= len(data), Problem.PNG, path)
        body = data[start : start + length]
        require(
            PNG_CRC.unpack_from(data, start + length) == (zlib.crc32(kind + body),),
            Problem.PNG,
            path,
        )
        kinds.append(kind)
        chunks.setdefault(kind, []).append(body)
    once = all(len(chunks.get(kind, [])) == 1 for kind in (IHDR, IEND))
    require(once and kinds[0] == IHDR and kinds[-1] == IEND and IDAT in chunks, Problem.PNG, path)
    return chunks


def predict(kind: Filter, left: int, up: int, corner: int) -> int:
    if kind == Filter.SUB:
        return left
    if kind == Filter.UP:
        return up
    if kind == Filter.AVERAGE:
        return (left + up) // 2
    estimate = left + up - corner
    return min((left, up, corner), key=lambda guess: abs(estimate - guess))


def unfilter(kind: Filter, line: bytes, above: bytes) -> bytes:
    if kind == Filter.NONE:
        return line
    row = bytearray(line)
    for x, value in enumerate(row):
        left, corner = (row[x - 1], above[x - 1]) if x else (0, 0)
        row[x] = (value + predict(kind, left, above[x], corner)) & BYTE
    return bytes(row)


def png_indices(data: bytes, width: int, height: int, path: Path) -> bytes:
    try:
        raw = zlib.decompress(data)
    except zlib.error as error:
        raise SpriteError(Problem.PNG, path) from error
    stride = width + 1
    require(len(raw) == stride * height, Problem.PNG, path)
    rows = [bytes(width)]
    for at in range(0, len(raw), stride):
        require(raw[at] <= Filter.PAETH, Problem.PNG, path)
        rows.append(unfilter(Filter(raw[at]), raw[at + 1 : at + stride], rows[-1]))
    return b"".join(rows[1:])


def read_png(path: Path, size: tuple[int, int], palette: Palette, indices: int) -> str:
    data = path.read_bytes()
    chunks = png_chunks(data, path)
    header = (*size, BIT_DEPTH, INDEXED_COLOR, DEFLATE, ADAPTIVE_FILTERS, NOT_INTERLACED)
    ihdr = chunks[IHDR][0]
    require(
        len(ihdr) == PNG_HEADER.size and PNG_HEADER.unpack(ihdr) == header,
        Problem.PNG_FORMAT,
        path,
    )
    master = palette.master()
    alphas = [bytes([CLEAR, *[OPAQUE] * opaque]) for opaque in range(len(master))]
    require(
        chunks.get(PLTE) == [bytes.fromhex("".join(master))]
        and len(chunks.get(TRNS, [])) == 1
        and chunks[TRNS][0] in alphas
        and not COLOR_SPACE_CHUNKS & chunks.keys(),
        Problem.PNG_COLORS,
        path,
    )
    pixels = png_indices(b"".join(chunks[IDAT]), *size, path)
    require(max(pixels, default=CLEAR) < indices, Problem.PNG_INDEX, path)
    return "data:image/png;base64," + base64.b64encode(data).decode("ascii")
