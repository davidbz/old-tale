"""Ground tiles: a 4 m slab per terrain of data/terrain.tbl, with features inside its diamond."""

import itertools
import math
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass

from damage import between, draws
from item import Animation, Item, Layer, Sheet, Variant
from model import (
    Axis,
    Look,
    Model,
    Paint,
    Part,
    Ramp,
    Shape,
    Transform,
    Weathering,
    dot,
    flatten,
    rotate,
    translate,
)

type Span = tuple[float, float]

NAME = "terrain"
GROUND_LIGHT = 0.62
TILE_LOOK = Look(directions=1, outline=False, light_scale=GROUND_LIGHT)
FRAMES = 4
ALTERNATE_MS = 1000
HALF = 0.5

SIDE = 4.0
SLAB_DEPTH = 0.0002
SCATTER_REACH = 1.55
HALF_TURN = 180
ASPECT: Span = (0.6, 1.0)

ACROSS_PX_PER_M = 8
INTO_PX_PER_M = 4
HEIGHT_PX_PER_M = 4 * math.sqrt(6)
SCREEN_FROM_MODEL = (
    (ACROSS_PX_PER_M, -ACROSS_PX_PER_M, 0),
    (-INTO_PX_PER_M, -INTO_PX_PER_M, -HEIGHT_PX_PER_M),
)
HALF_TILE_WIDTH_PX = 32
HALF_TILE_HEIGHT_PX = 16
DIAMOND_EDGES = tuple(
    (across / HALF_TILE_WIDTH_PX, down / HALF_TILE_HEIGHT_PX)
    for across, down in itertools.product((1, -1), repeat=2)
)

GRASS_SCATTER_SEED = 0
MUD_SCATTER_SEED = 100
ROAD_SCATTER_SEED = 200
GRASS_PAINT_SEED = 11
MUD_PAINT_SEED = 21
ROAD_PAINT_SEED = 31
WATER_PAINT_SEED = 41

TURF_DIRT = Weathering(mud=0.45, dust=0.25, rust=0, scorch=0)
TUFT_DIRT = Weathering(mud=0.2, dust=0.1, rust=0, scorch=0)
CLOD_DIRT = Weathering(mud=0, dust=0.3, rust=0, scorch=0)
EARTH_DIRT = Weathering(mud=0.3, dust=0.35, rust=0, scorch=0)
LUMP_DIRT = Weathering(mud=0.5, dust=0.2, rust=0, scorch=0)
PUDDLE_DIRT = Weathering(mud=0.25, dust=0, rust=0, scorch=0)
BED_DIRT = Weathering(mud=0.3, dust=0.25, rust=0, scorch=0)
RIDGE_DIRT = Weathering(mud=0.3, dust=0.3, rust=0, scorch=0)
STONE_DIRT = Weathering(mud=0.2, dust=0.4, rust=0, scorch=0)
WATER_DIRT = Weathering(mud=0.1, dust=0, rust=0, scorch=0.15)

PUDDLES = 3
PUDDLE_REACH = 1.2
PUDDLE_WIDTH: Span = (0.5, 0.9)
PUDDLE_ASPECT = 0.7
PUDDLE_DEPTH = 0.002

RIDGE_XS = (-1.25, 0.0, 1.25)
RIDGE_SIDE = 0.22
RIDGE_LENGTH = 2.9
RIDGE_SINK = -0.09
RIDGE_TILT_DEGREES = 45


class TileError(ValueError):
    def __init__(self, part: str) -> None:
        super().__init__(f"part {part} rises past its tile's diamond")
        self.part = part


@dataclass(frozen=True)
class Scatter:
    name: str
    count: int
    width: Span
    height: Span


TUFTS = Scatter("tuft", 34, width=(0.35, 0.6), height=(0.25, 0.4))
CLODS = Scatter("clod", 5, width=(0.3, 0.5), height=(0.15, 0.25))
LUMPS = Scatter("lump", 24, width=(0.3, 0.7), height=(0.2, 0.35))
STONES = Scatter("stone", 14, width=(0.12, 0.25), height=(0.08, 0.14))


def box_reach(half: list[float]) -> float:
    return sum(abs(value) for value in half)


SHAPE_REACH: dict[Shape, Callable[[list[float]], float]] = {
    Shape.BOX: box_reach,
    Shape.WEDGE: box_reach,
    Shape.ELLIPSOID: lambda half: math.hypot(*half),
    Shape.CYLINDER: lambda half: math.hypot(half[0], half[1]) + abs(half[2]),
}


def reach(part: Part, placed: Transform, edge: tuple[float, float]) -> float:
    rows = zip(*SCREEN_FROM_MODEL, strict=True)
    toward = [edge[0] * across + edge[1] * down for across, down in rows]
    local = [dot(column, toward) for column in zip(*placed.rotation, strict=True)]
    half = [extent * HALF * value for extent, value in zip(part.size, local, strict=True)]
    return dot(toward, placed.translation) + SHAPE_REACH[part.shape](half)


def check_inside_diamond(features: Iterable[Part]) -> None:
    for part, placed in flatten(features):
        if any(reach(part, placed, edge) > 1 for edge in DIAMOND_EDGES):
            raise TileError(part.name)


def tile(ground: Paint, features: Iterable[Part]) -> Model:
    raised = tuple(features)
    check_inside_diamond(raised)
    at = translate(0, 0, -SLAB_DEPTH * HALF)
    return Model((Part("slab", Shape.BOX, (SIDE, SIDE, SLAB_DEPTH), ground, at), *raised))


def scatter(draw: Iterator[float], spread: Scatter, paint: Paint) -> list[Part]:
    parts = []
    for k in range(spread.count):
        x = between(draw, -SCATTER_REACH, SCATTER_REACH)
        y = between(draw, -SCATTER_REACH, SCATTER_REACH)
        width = between(draw, *spread.width)
        height = between(draw, *spread.height)
        yaw = between(draw, 0, HALF_TURN)
        size = (width, width * between(draw, *ASPECT), height)
        at = translate(x, y, 0) @ rotate(Axis.Z, yaw)
        parts.append(Part(f"{spread.name}{k}", Shape.ELLIPSOID, size, paint, at))
    return parts


def grass(frame: int) -> Model:
    draw = draws(GRASS_SCATTER_SEED + frame)
    seed = GRASS_PAINT_SEED + frame
    tufts = scatter(draw, TUFTS, Paint("tuft", Ramp.OLIVE, seed + 1, TUFT_DIRT))
    clods = scatter(draw, CLODS, Paint("clod", Ramp.MUD, seed + 2, CLOD_DIRT))
    return tile(Paint("turf", Ramp.OLIVE, seed, TURF_DIRT), [*tufts, *clods])


def puddle(draw: Iterator[float], name: str, paint: Paint) -> Part:
    x = between(draw, -PUDDLE_REACH, PUDDLE_REACH)
    y = between(draw, -PUDDLE_REACH, PUDDLE_REACH)
    width = between(draw, *PUDDLE_WIDTH)
    size = (width, width * PUDDLE_ASPECT, PUDDLE_DEPTH)
    return Part(name, Shape.CYLINDER, size, paint, translate(x, y, PUDDLE_DEPTH * HALF))


def mud(frame: int) -> Model:
    draw = draws(MUD_SCATTER_SEED + frame)
    seed = MUD_PAINT_SEED + frame
    lumps = scatter(draw, LUMPS, Paint("lump", Ramp.MUD, seed + 1, LUMP_DIRT))
    water = Paint("puddle", Ramp.SNOW, seed + 2, PUDDLE_DIRT)
    puddles = [puddle(draw, f"puddle{k}", water) for k in range(PUDDLES)]
    return tile(Paint("earth", Ramp.MUD, seed, EARTH_DIRT), [*lumps, *puddles])


def ridge(name: str, x: float, paint: Paint) -> Part:
    size = (RIDGE_SIDE, RIDGE_LENGTH, RIDGE_SIDE)
    at = translate(x, 0, RIDGE_SINK) @ rotate(Axis.Y, RIDGE_TILT_DEGREES)
    return Part(name, Shape.BOX, size, paint, at)


def road(frame: int) -> Model:
    draw = draws(ROAD_SCATTER_SEED + frame)
    seed = ROAD_PAINT_SEED + frame
    verge = Paint("ridge", Ramp.MUD, seed + 1, RIDGE_DIRT)
    ridges = [ridge(f"ridge{k}", x, verge) for k, x in enumerate(RIDGE_XS)]
    stones = scatter(draw, STONES, Paint("stone", Ramp.GREY, seed + 2, STONE_DIRT))
    return tile(Paint("bed", Ramp.GREY, seed, BED_DIRT), [*ridges, *stones])


def water(frame: int) -> Model:
    return tile(Paint("surface", Ramp.GREY, WATER_PAINT_SEED + frame, WATER_DIRT), [])


TERRAINS: dict[str, Callable[[int], Model]] = {
    "grass": grass,
    "mud": mud,
    "road": road,
    "water": water,
}


def item() -> Item:
    alternates = Animation("alternates", (ALTERNATE_MS,) * FRAMES, loop=True)
    layer = Layer("tile")
    variants = tuple(
        Variant(name, (Sheet(layer, alternates, tuple(build(f) for f in range(FRAMES))),))
        for name, build in TERRAINS.items()
    )
    return Item(NAME, variants, TILE_LOOK)
