"""A light tank: a hull that drives on its tracks and a turret that turns and fires."""

import math
from collections.abc import Callable
from dataclasses import replace

from damage import bend, edit, emit, part_names, remove, scorch
from item import Animation, Item, Layer, Sheet, Variant
from model import (
    IDENTITY,
    Axis,
    Model,
    Paint,
    Part,
    Point,
    PointKind,
    Ramp,
    Shape,
    Transform,
    Vec3,
    Weathering,
    rotate,
    translate,
    triple,
)

type Span = tuple[float, float]
type Spans = tuple[Span, Span, Span]
type RodSize = tuple[float, float]

NAME = "light_tank"
SEED = 23
HALF = 0.5
QUARTER_TURN = 90
SIDES = (("left", 1), ("right", -1))

TRACE = 0.1
LIGHT = 0.25
MEDIUM = 0.45
HEAVY = 0.8

IDLE_FRAME_MS = 1000
MOVE_FRAME_MS = 100
MOVE_FRAMES = 4
FIRE_FRAME_MS = (40, 60, 80, 120)
RECOIL_STEPS = (0, 1, 0.5, 0.2)
RECOIL_LENGTH = 0.3


def around(center: float, extent: float) -> Span:
    return (center - extent * HALF, center + extent * HALF)


def top_of(spans: Spans) -> Vec3:
    (back, front), (right, left), (_, top) = spans
    return ((back + front) * HALF, (right + left) * HALF, top)


BELLY_Z = 0.35
DECK_Z = 1.0
ENGINE_DECK_Z = 1.08
ROOF_Z = 1.15
FRONT_PLATE_Z = (DECK_Z + ROOF_Z) * HALF
HULL_REAR_X = -2.05
ENGINE_DECK_FRONT_X = -0.35
GLACIS_X = 1.55
HULL_WIDTH = 1.3
HATCH_THICKNESS = 0.04
MOUNT = "turret_mount"
TURRET_MOUNT: Vec3 = (0.45, 0, ROOF_Z)

LOWER_HULL: Spans = ((HULL_REAR_X, GLACIS_X), around(0, HULL_WIDTH), (BELLY_Z, DECK_Z))
GLACIS: Spans = ((GLACIS_X, 2.15), around(0, HULL_WIDTH), (BELLY_Z, DECK_Z))
SUPERSTRUCTURE: Spans = ((ENGINE_DECK_FRONT_X, GLACIS_X), around(0, 1.5), (DECK_Z, ROOF_Z))
ENGINE_DECK: Spans = ((HULL_REAR_X, ENGINE_DECK_FRONT_X), around(0, 1.4), (DECK_Z, ENGINE_DECK_Z))
ENGINE_GRILLE: Spans = ((-1.45, -0.55), around(0, 0.8), (ENGINE_DECK_Z, 1.11))
DRIVER_HATCH: Spans = ((1.1, 1.45), (0.15, 0.6), (ROOF_Z, ROOF_Z + HATCH_THICKNESS))
JERRYCAN_X = (-2.0, -1.53)
JERRYCAN_Y = 0.23
JERRYCAN_WIDTH = 0.35
JERRYCAN_Z = (ENGINE_DECK_Z, 1.24)
TOOL_X = -1.05
TOOL_LENGTH = 0.9
SHOVEL: Spans = (around(TOOL_X, TOOL_LENGTH), (0.52, 0.64), (ENGINE_DECK_Z, 1.12))
MG_LENGTH = 0.36
MG: RodSize = (0.1, MG_LENGTH)
BOW_MG_AT: Vec3 = (GLACIS_X + MG_LENGTH * HALF, -0.35, FRONT_PLATE_Z)
MUFFLER_DIAMETER = 0.18
MUFFLER_LENGTH = 0.8
MUFFLER: RodSize = (MUFFLER_DIAMETER, MUFFLER_LENGTH)
MUFFLER_X = HULL_REAR_X - MUFFLER_DIAMETER * HALF
MUFFLER_Z = 0.8
EXHAUST_AT: Vec3 = (MUFFLER_X, -MUFFLER_LENGTH * HALF, MUFFLER_Z)

TRACK_WIDTH = 0.44
TRACK_HEIGHT = 0.72
TRACK_END: RodSize = (TRACK_HEIGHT, TRACK_WIDTH)
TRACK_RUN = 3.7
TRACK_Y = (HULL_WIDTH + TRACK_WIDTH) * HALF
AXLE_Z = TRACK_HEIGHT * HALF
ROAD_WHEELS = 4
WHEEL_DIAMETER = 0.56
WHEEL: RodSize = (WHEEL_DIAMETER, 0.5)
WHEEL_SPACING = 0.7
TRACK_THICKNESS = 0.04
WHEEL_Z = TRACK_THICKNESS + WHEEL_DIAMETER * HALF
HUB: RodSize = (0.44, 0.48)
LINKS = 10
LINK_SPACING = 0.36
LINK_LENGTH = 0.12
LINK_HEIGHT = 0.04
LINK_Z = (TRACK_HEIGHT, TRACK_HEIGHT + LINK_HEIGHT)
FENDER_SIZE: Vec3 = (0.7, 0.56, 0.08)
FENDER_X = 1.95
FENDER_Z = 0.8
FENDER_TILT_DEGREES = 12
SKIRT_LENGTH = 2.9
SKIRT_THICKNESS = 0.06
SKIRT_GAP = 0.06
SKIRT_Y = TRACK_Y + TRACK_WIDTH * HALF + SKIRT_GAP
SKIRT_Z = (0.38, 0.82)

TURRET_REAR_X = -0.87
TURRET_HEIGHT = 0.58
TURRET_WIDTH = 1.44
TURRET_BODY: Spans = ((TURRET_REAR_X, 0.63), around(0, TURRET_WIDTH), (0, TURRET_HEIGHT))
GUN_Z = 0.31
MANTLET_X = 0.67
MANTLET_DIAMETER = 0.44
MANTLET: RodSize = (MANTLET_DIAMETER, 0.68)
SLEEVE_LENGTH = 0.4
SLEEVE: RodSize = (0.26, SLEEVE_LENGTH)
SLEEVE_AT: Vec3 = (MANTLET_X + (MANTLET_DIAMETER + SLEEVE_LENGTH) * HALF, 0, GUN_Z)
BARREL_LENGTH = 2.15
BARREL: RodSize = (0.2, BARREL_LENGTH)
BRAKE_LENGTH = 0.2
BRAKE: RodSize = (0.3, BRAKE_LENGTH)
CUPOLA_HEIGHT = 0.22
CUPOLA: RodSize = (0.6, CUPOLA_HEIGHT)
CUPOLA_AT: Vec3 = (-0.42, 0.3, TURRET_HEIGHT + CUPOLA_HEIGHT * HALF)
CUPOLA_HATCH: RodSize = (0.5, HATCH_THICKNESS)
CUPOLA_HATCH_AT: Vec3 = (-0.42, 0.3, TURRET_HEIGHT + CUPOLA_HEIGHT + HATCH_THICKNESS * HALF)
STOWAGE_BIN: Spans = ((-1.17, TURRET_REAR_X), around(0, 1.1), (0.1, 0.46))


def dirt(mud: float, dust: float, rust: float) -> Weathering:
    return Weathering(mud=mud, dust=dust, rust=rust, scorch=0)


HULL_PAINT = Paint("hull_paint", Ramp.FACTION, SEED, dirt(MEDIUM, LIGHT, TRACE), Ramp.OLIVE)
GLACIS_PAINT = Paint("glacis_paint", Ramp.FACTION, SEED, dirt(MEDIUM, LIGHT, TRACE), Ramp.OLIVE)
TURRET_PAINT = Paint("turret_paint", Ramp.FACTION, SEED, dirt(MEDIUM, LIGHT, TRACE), Ramp.OLIVE)
RUNNING_GEAR = Paint("running_gear", Ramp.FACTION, SEED, dirt(HEAVY, LIGHT, TRACE))
TRACK = Paint("track", Ramp.GREY, SEED, dirt(MEDIUM, TRACE, LIGHT))
LINK = Paint("link", Ramp.GREY, SEED, dirt(TRACE, LIGHT, TRACE))
STEEL = Paint("steel", Ramp.GREY, SEED, dirt(LIGHT, LIGHT, LIGHT))
GUN = Paint("gun", Ramp.GREY, SEED, dirt(TRACE, TRACE, 0))
EXHAUST = Paint("exhaust", Ramp.RUST, SEED, dirt(LIGHT, LIGHT, HEAVY))
WOOD = Paint("wood", Ramp.MUD, SEED, dirt(TRACE, MEDIUM, TRACE))
CAN = Paint("can", Ramp.OLIVE, SEED, dirt(LIGHT, MEDIUM, MEDIUM))

AXIS_TURNS = {
    Axis.X: rotate(Axis.Y, QUARTER_TURN),
    Axis.Y: rotate(Axis.X, QUARTER_TURN),
    Axis.Z: IDENTITY,
}


def block(name: str, shape: Shape, material: Paint, spans: Spans) -> Part:
    size = triple([high - low for low, high in spans])
    center = triple([(low + high) * HALF for low, high in spans])
    return Part(name, shape, size, material, translate(*center))


def rod(name: str, material: Paint, size: RodSize, axis: Axis, at: Vec3) -> Part:
    diameter, length = size
    turned = translate(*at) @ AXIS_TURNS[axis]
    return Part(name, Shape.CYLINDER, (diameter, diameter, length), material, turned)


def fender(name: str, x: float, y: float, tilt: float) -> Part:
    tilted = translate(x, y, FENDER_Z) @ rotate(Axis.Y, tilt)
    return Part(name, Shape.BOX, FENDER_SIZE, HULL_PAINT, tilted)


def link_x(index: int, frame: int) -> float:
    return (index - LINKS * HALF) * LINK_SPACING + frame * LINK_SPACING / MOVE_FRAMES


def wheel_x(index: int) -> float:
    return (index - (ROAD_WHEELS - 1) * HALF) * WHEEL_SPACING


def running_gear(side: str, sign: int, frame: int) -> list[Part]:
    y = sign * TRACK_Y
    track_y = around(y, TRACK_WIDTH)
    end = TRACK_RUN * HALF
    skirt = (around(0, SKIRT_LENGTH), around(sign * SKIRT_Y, SKIRT_THICKNESS), SKIRT_Z)
    return [
        block(f"{side}_track", Shape.BOX, TRACK, ((-end, end), track_y, (0, TRACK_HEIGHT))),
        rod(f"{side}_track_front", TRACK, TRACK_END, Axis.Y, (end, y, AXLE_Z)),
        rod(f"{side}_track_rear", TRACK, TRACK_END, Axis.Y, (-end, y, AXLE_Z)),
        rod(f"{side}_sprocket", RUNNING_GEAR, HUB, Axis.Y, (end, y, AXLE_Z)),
        rod(f"{side}_idler", RUNNING_GEAR, HUB, Axis.Y, (-end, y, AXLE_Z)),
        *(
            rod(f"{side}_road_wheel_{i + 1}", RUNNING_GEAR, WHEEL, Axis.Y, (wheel_x(i), y, WHEEL_Z))
            for i in range(ROAD_WHEELS)
        ),
        fender(f"{side}_front_fender", FENDER_X, y, FENDER_TILT_DEGREES),
        fender(f"{side}_rear_fender", -FENDER_X, y, -FENDER_TILT_DEGREES),
        block(f"{side}_skirt", Shape.BOX, HULL_PAINT, skirt),
        *(
            block(
                f"{side}_link_{i + 1}",
                Shape.BOX,
                LINK,
                (around(link_x(i, frame), LINK_LENGTH), track_y, LINK_Z),
            )
            for i in range(LINKS)
        ),
    ]


def body() -> list[Part]:
    return [
        block("lower_hull", Shape.BOX, HULL_PAINT, LOWER_HULL),
        block("glacis", Shape.WEDGE, GLACIS_PAINT, GLACIS),
        block("superstructure", Shape.BOX, HULL_PAINT, SUPERSTRUCTURE),
        block("engine_deck", Shape.BOX, HULL_PAINT, ENGINE_DECK),
        block("engine_grille", Shape.BOX, HULL_PAINT, ENGINE_GRILLE),
        block("driver_hatch", Shape.BOX, HULL_PAINT, DRIVER_HATCH),
        rod("bow_mg", STEEL, MG, Axis.X, BOW_MG_AT),
        rod("muffler", EXHAUST, MUFFLER, Axis.Y, (MUFFLER_X, 0, MUFFLER_Z)),
        block("shovel", Shape.BOX, WOOD, SHOVEL),
        *(
            block(
                f"{side}_jerrycan",
                Shape.BOX,
                CAN,
                (JERRYCAN_X, around(sign * JERRYCAN_Y, JERRYCAN_WIDTH), JERRYCAN_Z),
            )
            for side, sign in SIDES
        ),
    ]


def hull(frame: int) -> Model:
    gear = [part for side, sign in SIDES for part in running_gear(side, sign, frame)]
    points = (
        Point(MOUNT, PointKind.MOUNT, TURRET_MOUNT),
        Point("engine_smoke", PointKind.SMOKE, EXHAUST_AT),
    )
    return Model((*body(), *gear), points)


def turret(recoil: float) -> Model:
    muzzle_x = MANTLET_X + BARREL_LENGTH - recoil
    parts = (
        block("turret", Shape.BOX, TURRET_PAINT, TURRET_BODY),
        rod("mantlet", TURRET_PAINT, MANTLET, Axis.Y, (MANTLET_X, 0, GUN_Z)),
        rod("recoil_sleeve", GUN, SLEEVE, Axis.X, SLEEVE_AT),
        rod("barrel", GUN, BARREL, Axis.X, (muzzle_x - BARREL_LENGTH * HALF, 0, GUN_Z)),
        rod("muzzle_brake", GUN, BRAKE, Axis.X, (muzzle_x - BRAKE_LENGTH * HALF, 0, GUN_Z)),
        rod("cupola", TURRET_PAINT, CUPOLA, Axis.Z, CUPOLA_AT),
        rod("cupola_hatch", TURRET_PAINT, CUPOLA_HATCH, Axis.Z, CUPOLA_HATCH_AT),
        block("stowage_bin", Shape.BOX, TURRET_PAINT, STOWAGE_BIN),
    )
    muzzle = Point("muzzle", PointKind.MUZZLE, (muzzle_x, 0, GUN_Z))
    return Model(parts, (muzzle,), ground=-ROOF_Z)


HULL = Layer("hull")
TURRET = Layer("turret", HULL, MOUNT)
WRECK = Layer("wreck")
IDLE = Animation("idle", (IDLE_FRAME_MS,), loop=True)
MOVE = Animation("move", (MOVE_FRAME_MS,) * MOVE_FRAMES, loop=True)
FIRE = Animation("fire", FIRE_FRAME_MS, loop=False)

DAMAGED_SEED = 31
HEAVY_SEED = 47
WRECK_SEED = 59
FRONT_SCORCH = 0.6
DAMAGED_SCORCH = 0.35
DAMAGED_TURRET_SCORCH = 0.3
SKIRT_HANG_DEGREES = 14
HEAVY_FRONT_SCORCH = 0.85
HEAVY_SCORCH = 0.45
WRECK_SOOT = 0.85
WRECK_SOOTED = ("engine_deck", "engine_grille", "driver_hatch", "cupola", "cupola_hatch", "muffler")
WRECK_SETTLE_DEGREES = 4
WRECK_STEEL_PAINTS = (TRACK.name, LINK.name, RUNNING_GEAR.name)
WRECK_STEEL_RUST = 0.2
FENDER_BEND_DEGREES = 35
FENDERS = tuple(f"{side}_{end}_fender" for side, _ in SIDES for end in ("front", "rear"))
TOOLS = ("shovel",)
SKIRTS = tuple(f"{side}_skirt" for side, _ in SIDES)
BROKEN_TRACK = ("left_track", "left_track_front", *(f"left_link_{i + 1}" for i in range(LINKS)))
TRACK_OUTER_Y = TRACK_Y + TRACK_WIDTH * HALF
THROWN_TRACK_SHARE = 0.85
THROWN_TRACK_GAP = 0.75
THROWN_TRACK_X = 0.4
THROWN_TRACK_SIZE: Vec3 = (TRACK_RUN * THROWN_TRACK_SHARE, TRACK_WIDTH, TRACK_THICKNESS)
THROWN_TRACK_AT: Vec3 = (THROWN_TRACK_X, TRACK_OUTER_Y + THROWN_TRACK_GAP, TRACK_THICKNESS * HALF)
THROWN_TRACK_DEGREES = 14
BLOWN_TURRET_BEHIND = 1.1
BLOWN_TURRET_AT: Vec3 = (HULL_REAR_X - BLOWN_TURRET_BEHIND, -1.3, 0)
BLOWN_TURRET_YAW_DEGREES = 145
BLOWN_TURRET_ROLL_DEGREES = 22
EMITTER_SPREAD = 0.15
HEAVY_EMITTERS = (
    Point("engine_fire", PointKind.FIRE, top_of(ENGINE_GRILLE)),
    Point("engine_deck_smoke", PointKind.SMOKE, top_of(ENGINE_GRILLE)),
    Point("hatch_smoke", PointKind.SMOKE, top_of(DRIVER_HATCH)),
)


def unharmed(model: Model) -> Model:
    return model


def emitters(model: Model, points: tuple[Point, ...], seed: int) -> Model:
    for index, point in enumerate(points):
        model = emit(model, point, EMITTER_SPREAD, seed + index)
    return model


def damaged(model: Model) -> Model:
    model = remove(model, FENDERS, 1, DAMAGED_SEED)
    remaining = [name for name in FENDERS if name in part_names(model)]
    model = bend(model, remaining, Axis.Z, FENDER_BEND_DEGREES, DAMAGED_SEED)
    model = bend(model, SKIRTS, Axis.Y, SKIRT_HANG_DEGREES, DAMAGED_SEED)
    model = scorch(model, (HULL_PAINT.name,), DAMAGED_SCORCH, DAMAGED_SEED)
    return scorch(model, (GLACIS_PAINT.name,), FRONT_SCORCH, DAMAGED_SEED)


def heavily_damaged(model: Model) -> Model:
    model = remove(damaged(model), TOOLS, len(TOOLS), HEAVY_SEED)
    model = remove(model, SKIRTS, 1, HEAVY_SEED)
    model = scorch(model, (GLACIS_PAINT.name,), HEAVY_FRONT_SCORCH, HEAVY_SEED)
    model = scorch(model, (HULL_PAINT.name,), HEAVY_SCORCH, HEAVY_SEED)
    return emitters(model, HEAVY_EMITTERS, HEAVY_SEED)


def damaged_turret(model: Model) -> Model:
    return scorch(model, (TURRET_PAINT.name,), DAMAGED_TURRET_SCORCH, DAMAGED_SEED)


def heavily_damaged_turret(model: Model) -> Model:
    return scorch(model, (TURRET_PAINT.name,), HEAVY_SCORCH, HEAVY_SEED)


def wreck() -> Model:
    broken = remove(heavily_damaged(hull(0)), BROKEN_TRACK, len(BROKEN_TRACK), WRECK_SEED)
    broken = edit(broken, lambda part: None if part.name in SKIRTS else part)
    settle = (
        translate(0, -TRACK_OUTER_Y, 0)
        @ rotate(Axis.X, -WRECK_SETTLE_DEGREES)
        @ translate(0, TRACK_OUTER_Y, 0)
    )
    lift = TURRET_WIDTH * HALF * math.sin(math.radians(BLOWN_TURRET_ROLL_DEGREES))
    lying = (
        translate(*BLOWN_TURRET_AT)
        @ translate(0, 0, lift)
        @ rotate(Axis.Z, BLOWN_TURRET_YAW_DEGREES)
        @ rotate(Axis.X, BLOWN_TURRET_ROLL_DEGREES)
    )
    thrown = Part(
        "thrown_track",
        Shape.BOX,
        THROWN_TRACK_SIZE,
        TRACK,
        translate(*THROWN_TRACK_AT) @ rotate(Axis.Z, THROWN_TRACK_DEGREES),
    )
    parts = (
        *placed(broken.parts, settle),
        *placed(heavily_damaged_turret(turret(0)).parts, lying),
        thrown,
    )
    heavy = {point.name for point in HEAVY_EMITTERS}
    burning = tuple(
        replace(point, at=(settle @ translate(*point.at)).translation)
        for point in broken.points
        if point.name in heavy
    )
    fire = (
        Point("turret_fire", PointKind.FIRE, (lying @ translate(*CUPOLA_HATCH_AT)).translation),
    )
    return rusted(emitters(Model(parts, burning), fire, WRECK_SEED))


def placed(parts: tuple[Part, ...], where: Transform) -> tuple[Part, ...]:
    return tuple(replace(part, transform=where @ part.transform) for part in parts)


def rusted(model: Model) -> Model:
    def burn(part: Part) -> Part:
        paint = part.material
        if not isinstance(paint, Paint):
            return part
        sooted = part.name in WRECK_SOOTED
        steel = paint.name in WRECK_STEEL_PAINTS
        weathering = replace(
            paint.weathering,
            dust=0,
            rust=WRECK_STEEL_RUST if steel else paint.weathering.rust,
            scorch=0,
            soot=WRECK_SOOT if sooted else 0,
        )
        burnt = replace(
            paint,
            name=f"{paint.name}_soot" if sooted else paint.name,
            ramp=Ramp.GREY if steel else Ramp.RUST,
            camo=None,
            weathering=weathering,
        )
        return replace(part, material=burnt)

    return edit(model, burn)


def variant(
    name: str, hull_damage: Callable[[Model], Model], turret_damage: Callable[[Model], Model]
) -> Variant:
    moves = tuple(hull_damage(hull(frame)) for frame in range(MOVE_FRAMES))
    fires = tuple(turret_damage(turret(step * RECOIL_LENGTH)) for step in RECOIL_STEPS)
    return Variant(
        name,
        (
            Sheet(HULL, IDLE, (hull_damage(hull(0)),)),
            Sheet(HULL, MOVE, moves),
            Sheet(TURRET, IDLE, (turret_damage(turret(0)),)),
            Sheet(TURRET, FIRE, fires),
        ),
    )


def item() -> Item:
    return Item(
        NAME,
        (
            variant("pristine", unharmed, unharmed),
            variant("damaged", damaged, damaged_turret),
            variant("heavily_damaged", heavily_damaged, heavily_damaged_turret),
            Variant("wreck", (Sheet(WRECK, IDLE, (wreck(),)),)),
        ),
    )
