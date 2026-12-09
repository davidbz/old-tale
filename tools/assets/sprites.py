"""Reads the palette, and an item's manifest, sprite sheets, and PNGs (docs/asset-formats.md)."""

import base64
import struct
import zlib
from collections.abc import Mapping
from dataclasses import dataclass
from enum import Enum, IntEnum
from pathlib import Path

from tbl import (
    NAME,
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
MAX_RAMPS = 31
MAX_FACTIONS = 8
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
DIRECTIONS = 32
DIRECTION_COUNTS = (1, DIRECTIONS)
NO_PARENT = "none"
ITEM_SUFFIX = ".item"
POINT_KINDS = frozenset({"mount", "muzzle", "fire", "smoke"})
LOOPS = (0, 1)
PAIR = 2

ITEM_KINDS = {
    "item": Kind(named=False, required=frozenset({"version", "variants"})),
    "layer": Kind(named=True, required=frozenset({"parent"}), optional=frozenset({"mount"})),
    "variant": Kind(named=True, any_key=True),
    "animation": Kind(named=True, required=frozenset({"frame_ms", "loop"})),
}
SHEET_KINDS = {
    "sheet": Kind(
        named=False, required=frozenset({"version", "directions", "frames", "cell", "anchor"})
    ),
    "point": Kind(named=True, any_key=True),
}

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
    SIZE = "has more ramps than the 256 colors of an indexed PNG hold, or more than 8 factions"
    UNKNOWN = "names something its file doesn't define"
    PNG = "is not a whole PNG with correct CRCs that ends at IEND"
    PNG_FORMAT = "is not an 8-bit indexed, non-interlaced PNG of its sheet's size"
    PNG_COLORS = "has a PLTE, tRNS, or color space other than the master palette's"
    PNG_INDEX = "has a pixel index that its palette or shadow sheet doesn't have"
    ITEM_NAME = "is not named ITEM.item, with ITEM a name"
    DIRECTIONS = f"has a direction count other than 1 or {DIRECTIONS}"
    MIXED_DIRECTIONS = "has sheets with different direction counts"
    VARIANTS = "lists variants that differ from its variant sections"
    REPEAT = "names one thing twice in a list"
    EMPTY_VARIANT = "draws no layer"
    NONE_LAYER = "names a layer none, which means no parent"
    LOOP = "has a layer that is its own ancestor"
    MOUNT = "has a mount without a parent, or a parent without a mount"
    PARENT = "draws a layer without its parent"
    NO_MOUNT = "has a parent sheet without the mount point"
    NUMBER = "has a frame time, cell size, or loop out of range"
    FRAMES = "has a frame count that differs from its animation's frame_ms"
    POINT_KIND = "has a point kind outside mount, muzzle, fire, and smoke"
    DUPLICATE = "is a second item with the same name"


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


def check_table(path: Path, sections: list[Section], kinds: Mapping[str, Kind]) -> None:
    try:
        check_schema(sections, kinds)
    except TblError as error:
        error.add_note(str(path))
        raise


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
    require(len(ramps) <= MAX_RAMPS and len(factions) <= MAX_FACTIONS, Problem.SIZE, path)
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


@dataclass(frozen=True)
class Point:
    kind: str
    offsets: list[list[int]]


@dataclass(frozen=True)
class Sheet:
    directions: int
    frames: int
    cell: list[int]
    anchor: list[int]
    points: dict[str, Point]
    png: str
    shadow: str


@dataclass(frozen=True)
class Layer:
    name: str
    parent: str | None
    mount: str | None


@dataclass(frozen=True)
class Animation:
    frame_ms: list[int]
    loop: bool


@dataclass(frozen=True)
class Variant:
    name: str
    layers: dict[str, list[str]]


@dataclass(frozen=True)
class Item:
    name: str
    palette: Palette
    layers: list[Layer]
    animations: dict[str, Animation]
    variants: list[Variant]
    sheets: dict[str, Sheet]


def direction_keys(directions: int) -> list[str]:
    return [f"d{direction:02d}" for direction in range(directions)]


def read_point(section: Section, where: str, directions: int) -> Point:
    kind = section.value("kind", read_name)
    require(kind in POINT_KINDS, Problem.POINT_KIND, where)
    offsets = [section.values(key, read_integer, PAIR) for key in direction_keys(directions)]
    return Point(kind, offsets)


def read_sheet(folder: Path, name: str, frames: int, palette: Palette) -> Sheet:
    path = folder / f"{name}.sheet"
    sections = read_table(path, SHEET_KINDS, "sheet")
    sheet = only(sections, "sheet")
    directions = sheet.value("directions", read_integer)
    require(directions in DIRECTION_COUNTS, Problem.DIRECTIONS, path)
    point_keys = frozenset({"kind", *direction_keys(directions)})
    check_table(path, sections, {**SHEET_KINDS, "point": Kind(named=True, required=point_keys)})
    require(sheet.value("frames", read_integer) == frames, Problem.FRAMES, path)
    width, height = sheet.values("cell", read_integer, PAIR)
    require(width > 0 and height > 0, Problem.NUMBER, path)
    points = {
        p: read_point(s, f"{path}: point {p}", directions)
        for p, s in named(sections, "point").items()
    }
    size = (width * directions, height * frames)
    return Sheet(
        directions,
        frames,
        [width, height],
        sheet.values("anchor", read_integer, PAIR),
        points,
        read_png(folder / f"{name}.png", size, palette, len(palette.master())),
        read_png(folder / f"{name}.shadow.png", size, palette, SHADOW_INDICES),
    )


def read_layer(name: str, section: Section) -> Layer:
    parent = section.value("parent", read_name)
    mount = section.value("mount", read_name) if "mount" in section.fields else None
    require((parent == NO_PARENT) == (mount is None), Problem.MOUNT, f"layer {name}")
    return Layer(name, None if parent == NO_PARENT else parent, mount)


def read_layers(sections: list[Section], path: Path) -> dict[str, Layer]:
    layers = {name: read_layer(name, s) for name, s in named(sections, "layer").items()}
    require(NO_PARENT not in layers, Problem.NONE_LAYER, path)
    for layer in layers.values():
        where = f"{path}: layer {layer.name}"
        seen = {layer.name}
        parent = layer.parent
        while parent is not None:
            require(parent not in seen, Problem.LOOP, where)
            seen.add(parent)
            parent = lookup(layers, parent, where).parent
    return layers


def read_animation(name: str, section: Section) -> Animation:
    frame_ms = section.values("frame_ms", read_integer)
    loop = section.value("loop", read_integer)
    require(min(frame_ms) > 0 and loop in LOOPS, Problem.NUMBER, f"animation {name}")
    return Animation(frame_ms, bool(loop))


def unique_names(section: Section, key: str, where: str) -> list[str]:
    names = section.values(key, read_name)
    require(len(set(names)) == len(names), Problem.REPEAT, f"{where}: {key}")
    return names


def check_mounts(item: Item, variant: Variant) -> None:
    layers = {layer.name: layer for layer in item.layers}
    for name in variant.layers:
        layer = layers[name]
        if layer.parent is None or layer.mount is None:
            continue
        for animation in variant.layers[layer.parent]:
            parent = f"{item.name}.{variant.name}.{layer.parent}.{animation}"
            mount = item.sheets[parent].points.get(layer.mount)
            require(mount is not None and mount.kind == "mount", Problem.NO_MOUNT, parent)


def read_item(path: Path, palette: Palette) -> Item:
    name = path.name.removesuffix(ITEM_SUFFIX)
    named_right = path.name.endswith(ITEM_SUFFIX) and NAME.fullmatch(name) is not None
    require(named_right, Problem.ITEM_NAME, path)
    sections = read_table(path, ITEM_KINDS, "item")
    layers = read_layers(sections, path)
    animations = {n: read_animation(n, s) for n, s in named(sections, "animation").items()}
    order = unique_names(only(sections, "item"), "variants", str(path))
    found = named(sections, "variant")
    require(sorted(order) == sorted(found), Problem.VARIANTS, path)
    item = Item(name, palette, list(layers.values()), animations, [], {})
    for variant_name in order:
        where = f"{path}: variant {variant_name}"
        section = found[variant_name]
        require(bool(section.fields), Problem.EMPTY_VARIANT, where)
        variant = Variant(
            variant_name, {k: unique_names(section, k, where) for k in section.fields}
        )
        for drawn, animation_names in variant.layers.items():
            layer_where = f"{where}, layer {drawn}"
            parent = lookup(layers, drawn, layer_where).parent
            require(parent is None or parent in variant.layers, Problem.PARENT, layer_where)
            for animation in animation_names:
                frames = len(lookup(animations, animation, layer_where).frame_ms)
                sheet = f"{item.name}.{variant_name}.{drawn}.{animation}"
                item.sheets[sheet] = read_sheet(path.parent, sheet, frames, palette)
        item.variants.append(variant)
        check_mounts(item, variant)
    directions = {sheet.directions for sheet in item.sheets.values()}
    require(len(directions) == 1, Problem.MIXED_DIRECTIONS, path)
    return item
