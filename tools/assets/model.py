"""One frame of one layer of an asset, written as a *.model file of docs/asset-formats.md."""

from __future__ import annotations

import itertools
import math
import re
from collections.abc import Iterable, Iterator
from dataclasses import asdict, dataclass
from decimal import ROUND_HALF_UP, Decimal
from enum import Enum
from typing import Protocol

from sprites import DIRECTION_COUNTS, DIRECTIONS

FORMAT_VERSION = 1
NAME = re.compile(r"[a-z0-9_]+")
DECIMAL_DIGITS = 4
DECIMAL_STEP = Decimal(1).scaleb(-DECIMAL_DIGITS)
LARGEST_DECIMAL = Decimal(2**63 - 1).scaleb(-DECIMAL_DIGITS)
MAX_SEED = 2**31 - 1
MAX_SHADE = 7
ROTATION_TOLERANCE = 1e-9
DIMENSIONS = 3
MAX_PARTS = 64
MAX_MATERIALS = 32
MAX_POINTS = 32

type Vec3 = tuple[float, float, float]
type Matrix3 = tuple[Vec3, Vec3, Vec3]
type Fields = list[tuple[str, str]]


class Rule(Enum):
    NAME = "is not a name of a to z, 0 to 9, and _"
    NUMBER = f"is not a finite number from -{LARGEST_DECIMAL} to {LARGEST_DECIMAL}"
    DUPLICATE = "names two different things"
    ROTATION = "is not a rotation"
    SEED = f"has a seed outside 0 to {MAX_SEED}"
    WEATHERING = "has a weathering amount outside 0 to 1"
    FIRE_PAINT = "paints with the fire ramp, which only a Glow uses"
    SHADE = f"has a shade outside 0 to {MAX_SHADE}"
    SIZE = "has a size that isn't above 0 at four fraction digits"
    NO_PARTS = "has no parts"
    FULL = f"has over {MAX_PARTS} parts, {MAX_MATERIALS} materials, or {MAX_POINTS} points"
    LOOK = f"has a direction count other than 1 or {DIRECTIONS}, or a light scale outside 0 to 1"


class ModelError(ValueError):
    def __init__(self, rule: Rule, subject: str) -> None:
        super().__init__(f"{subject} {rule.value}")
        self.rule = rule


class Named(Protocol):
    @property
    def name(self) -> str: ...


def check_name(name: str, what: str) -> None:
    if not NAME.fullmatch(name):
        raise ModelError(Rule.NAME, f"{what} {name!r}")


def check_seed(seed: int, what: str) -> None:
    if not 0 <= seed <= MAX_SEED:
        raise ModelError(Rule.SEED, what)


def rounded(value: float) -> Decimal:
    exact = Decimal(value)
    if not exact.is_finite() or abs(exact) > LARGEST_DECIMAL:
        raise ModelError(Rule.NUMBER, str(value))
    return exact.quantize(DECIMAL_STEP, rounding=ROUND_HALF_UP)


def decimal_text(value: float) -> str:
    text = f"{rounded(value):f}".rstrip("0").rstrip(".")
    return "0" if text in {"", "-0"} else text


def decimals_text(values: Iterable[float]) -> str:
    return " ".join(decimal_text(value) for value in values)


class Axis(Enum):
    X = "x"
    Y = "y"
    Z = "z"


@dataclass(frozen=True)
class Transform:
    rotation: Matrix3 = ((1, 0, 0), (0, 1, 0), (0, 0, 1))
    translation: Vec3 = (0, 0, 0)

    def __post_init__(self) -> None:
        r = self.rotation
        for i, j in itertools.product(range(DIMENSIONS), range(DIMENSIONS)):
            if abs(dot(r[i], r[j]) - (i == j)) > ROTATION_TOLERANCE:
                raise ModelError(Rule.ROTATION, str(r))
        if dot(cross(r[0], r[1]), r[2]) < 0:
            raise ModelError(Rule.ROTATION, str(r))

    def __matmul__(self, inner: Transform) -> Transform:
        columns = list(zip(*inner.rotation, strict=True))
        rows = [triple([dot(row, column) for column in columns]) for row in self.rotation]
        moved = [
            dot(row, inner.translation) + offset
            for row, offset in zip(self.rotation, self.translation, strict=True)
        ]
        return Transform(triple(rows), triple(moved))


def dot(u: Iterable[float], v: Iterable[float]) -> float:
    return sum(a * b for a, b in zip(u, v, strict=True))


def cross(u: Vec3, v: Vec3) -> Vec3:
    return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])


def triple[T](values: list[T]) -> tuple[T, T, T]:
    a, b, c = values
    return (a, b, c)


IDENTITY = Transform()


def translate(x: float, y: float, z: float) -> Transform:
    return Transform(translation=(x, y, z))


def rotate(axis: Axis, degrees: float) -> Transform:
    c = math.cos(math.radians(degrees))
    s = math.sin(math.radians(degrees))
    rotations: dict[Axis, Matrix3] = {
        Axis.X: ((1, 0, 0), (0, c, -s), (0, s, c)),
        Axis.Y: ((c, 0, s), (0, 1, 0), (-s, 0, c)),
        Axis.Z: ((c, -s, 0), (s, c, 0), (0, 0, 1)),
    }
    return Transform(rotation=rotations[axis])


class Ramp(Enum):
    GREY = "grey"
    MUD = "mud"
    OLIVE = "olive"
    RUST = "rust"
    FACTION = "faction"
    FIRE = "fire"
    SNOW = "snow"


@dataclass(frozen=True)
class Weathering:
    mud: float
    dust: float
    rust: float
    scorch: float
    soot: float = 0

    def __post_init__(self) -> None:
        if not all(0 <= amount <= 1 for _, amount in self.amounts()):
            raise ModelError(Rule.WEATHERING, str(self))

    def amounts(self) -> list[tuple[str, float]]:
        return list(asdict(self).items())


@dataclass(frozen=True)
class Paint:
    name: str
    ramp: Ramp
    seed: int
    weathering: Weathering
    camo: Ramp | None = None

    def __post_init__(self) -> None:
        check_name(self.name, "material")
        check_seed(self.seed, f"material {self.name}")
        if Ramp.FIRE in (self.ramp, self.camo):
            raise ModelError(Rule.FIRE_PAINT, f"material {self.name}")


@dataclass(frozen=True)
class Glow:
    name: str
    shade: int
    seed: int

    def __post_init__(self) -> None:
        check_name(self.name, "material")
        check_seed(self.seed, f"material {self.name}")
        if not 0 <= self.shade <= MAX_SHADE:
            raise ModelError(Rule.SHADE, f"material {self.name}")


type Material = Paint | Glow


class Shape(Enum):
    BOX = "box"
    CYLINDER = "cylinder"
    ELLIPSOID = "ellipsoid"
    WEDGE = "wedge"


@dataclass(frozen=True)
class Part:
    name: str
    shape: Shape
    size: Vec3
    material: Material
    transform: Transform = IDENTITY
    children: tuple[Part, ...] = ()

    def __post_init__(self) -> None:
        check_name(self.name, "part")
        if any(rounded(extent) <= 0 for extent in self.size):
            raise ModelError(Rule.SIZE, f"part {self.name}")


class PointKind(Enum):
    MOUNT = "mount"
    MUZZLE = "muzzle"
    FIRE = "fire"
    SMOKE = "smoke"


@dataclass(frozen=True)
class Point:
    name: str
    kind: PointKind
    at: Vec3

    def __post_init__(self) -> None:
        check_name(self.name, "point")


type Placed = tuple[Part, Transform]


def flatten(parts: Iterable[Part], parent: Transform = IDENTITY) -> Iterator[Placed]:
    for part in parts:
        placed = parent @ part.transform
        yield part, placed
        yield from flatten(part.children, placed)


def unique_by_name[T: Named](things: Iterable[T], what: str) -> list[T]:
    seen: dict[str, T] = {}
    for thing in things:
        if seen.setdefault(thing.name, thing) != thing:
            raise ModelError(Rule.DUPLICATE, f"{what} {thing.name}")
    return list(seen.values())


def check_unique(names: Iterable[str], what: str) -> None:
    seen: set[str] = set()
    for name in names:
        if name in seen:
            raise ModelError(Rule.DUPLICATE, f"{what} {name}")
        seen.add(name)


@dataclass(frozen=True)
class Model:
    parts: tuple[Part, ...]
    points: tuple[Point, ...] = ()
    ground: float = 0

    def __post_init__(self) -> None:
        if not self.parts:
            raise ModelError(Rule.NO_PARTS, "a model")
        placed = [part for part, _ in flatten(self.parts)]
        check_unique((part.name for part in placed), "part")
        materials = unique_by_name((part.material for part in placed), "material")
        check_unique((point.name for point in self.points), "point")
        if (
            len(placed) > MAX_PARTS
            or len(materials) > MAX_MATERIALS
            or len(self.points) > MAX_POINTS
        ):
            raise ModelError(Rule.FULL, "a model")

    def point(self, name: str) -> Point | None:
        return next((point for point in self.points if point.name == name), None)


@dataclass(frozen=True)
class Look:
    directions: int = DIRECTIONS
    outline: bool = True
    light_scale: float = 1

    def __post_init__(self) -> None:
        if self.directions not in DIRECTION_COUNTS or not 0 <= self.light_scale <= 1:
            raise ModelError(Rule.LOOK, str(self))


DEFAULT_LOOK = Look()


def look_text(look: Look) -> Fields:
    return [
        ("directions", str(look.directions)),
        ("outline", str(int(look.outline))),
        ("light_scale", decimal_text(look.light_scale)),
    ]


def look_fields(look: Look) -> Fields:
    defaults = look_text(DEFAULT_LOOK)
    return [field for field in look_text(look) if field not in defaults]


def section(header: str, fields: Fields) -> str:
    return "".join([f"[{header}]\n", *(f"{key} = {value}\n" for key, value in fields)])


def material_fields(material: Material) -> Fields:
    if isinstance(material, Glow):
        return [
            ("ramp", Ramp.FIRE.value),
            ("pattern", "solid"),
            ("seed", str(material.seed)),
            ("shade", str(material.shade)),
        ]
    pattern = [("pattern", "solid")]
    if material.camo is not None:
        pattern = [("pattern", "camo"), ("pattern_ramp", material.camo.value)]
    return [
        ("ramp", material.ramp.value),
        *pattern,
        ("seed", str(material.seed)),
        *((key, decimal_text(amount)) for key, amount in material.weathering.amounts()),
    ]


def part_fields(part: Part, placed: Transform) -> Fields:
    rows = zip(placed.rotation, placed.translation, strict=True)
    matrix = [value for row, offset in rows for value in (*row, offset)]
    return [
        ("shape", part.shape.value),
        ("size", decimals_text(part.size)),
        ("transform", decimals_text(matrix)),
        ("material", part.material.name),
    ]


def write_model(model: Model, look: Look = DEFAULT_LOOK) -> str:
    placed = list(flatten(model.parts))
    materials = unique_by_name((part.material for part, _ in placed), "material")
    header = [
        ("version", str(FORMAT_VERSION)),
        ("ground", decimal_text(model.ground)),
        *look_fields(look),
    ]
    sections = [
        section("model", header),
        *(section(f"material {m.name}", material_fields(m)) for m in materials),
        *(section(f"part {part.name}", part_fields(part, at)) for part, at in placed),
        *(
            section(f"point {p.name}", [("kind", p.kind.value), ("at", decimals_text(p.at))])
            for p in model.points
        ),
    ]
    return "\n".join(sections)
