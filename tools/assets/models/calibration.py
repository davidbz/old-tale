"""One of each primitive and a 1.8 m figure, for checking scale, light, and palette."""

from item import Animation, Item, Layer, Sheet, Variant
from model import (
    Axis,
    Glow,
    Model,
    Paint,
    Part,
    Point,
    PointKind,
    Ramp,
    Shape,
    Transform,
    Weathering,
    rotate,
    translate,
)

NAME = "calibration"
SEED = 7
HALF = 0.5
LIGHT = 0.25
MEDIUM = 0.5
HEAVY = 0.8
EMBER_SHADE = 5
IDLE_FRAME_MS = 1000

ROW = 5
MIDDLE = 2
SPACING = 1.5
BOX_Y, CYLINDER_Y, ELLIPSOID_Y, WEDGE_Y, FIGURE_Y = (
    SPACING * (MIDDLE - slot) for slot in range(ROW)
)
SIDE = 1.0
CUBE = (SIDE, SIDE, SIDE)
EMBER_SIDE = 0.2

FIGURE_HEIGHT = 1.8
LEG_LENGTH = 0.85
HIP_OFFSET = 0.1
LIMB_WIDTH = 0.16
TORSO_DEPTH = 0.26
TORSO_WIDTH = 0.42
TORSO_HEIGHT = 0.6
ARM_LENGTH = 0.6
ARM_SWING_DEGREES = 12
HEAD_SIDE = 0.24
HELMET_WIDTH = 0.3
HELMET_HEIGHT = 0.16
TORSO_Z = LEG_LENGTH + TORSO_HEIGHT * HALF
HEAD_Z = LEG_LENGTH + TORSO_HEIGHT + HEAD_SIDE * HALF
HELMET_Z = FIGURE_HEIGHT - HELMET_HEIGHT * HALF

STEEL = Paint("steel", Ramp.GREY, SEED, Weathering(mud=LIGHT, dust=LIGHT, rust=HEAVY, scorch=0))
CAMO = Paint(
    "camo", Ramp.OLIVE, SEED, Weathering(mud=HEAVY, dust=MEDIUM, rust=0, scorch=0), camo=Ramp.MUD
)
SNOW = Paint("snow", Ramp.SNOW, SEED, Weathering(mud=MEDIUM, dust=0, rust=0, scorch=0))
BRICK = Paint(
    "brick", Ramp.RUST, SEED, Weathering(mud=LIGHT, dust=LIGHT, rust=0, scorch=HEAVY, soot=LIGHT)
)
UNIFORM = Paint("uniform", Ramp.FACTION, SEED, Weathering(mud=HEAVY, dust=LIGHT, rust=0, scorch=0))
HELMET = Paint("helmet", Ramp.OLIVE, SEED, Weathering(mud=0, dust=MEDIUM, rust=LIGHT, scorch=0))
SKIN = Paint("skin", Ramp.MUD, SEED, Weathering(mud=0, dust=LIGHT, rust=0, scorch=0))
EMBER = Glow("ember", EMBER_SHADE, SEED)


def on_ground(y: float) -> Transform:
    return translate(0, y, SIDE * HALF)


def limb(name: str, shape: Shape, length: float, at: Transform) -> Part:
    return Part(name, shape, (LIMB_WIDTH, LIMB_WIDTH, length), UNIFORM, at)


def figure() -> Part:
    hip = -(TORSO_HEIGHT + LEG_LENGTH) * HALF
    shoulder = (TORSO_WIDTH + LIMB_WIDTH) * HALF
    arm_z = (TORSO_HEIGHT - ARM_LENGTH) * HALF
    helmet = Part(
        "helmet",
        Shape.ELLIPSOID,
        (HELMET_WIDTH, HELMET_WIDTH, HELMET_HEIGHT),
        HELMET,
        translate(0, 0, HELMET_Z - HEAD_Z),
    )
    head = Part(
        "head",
        Shape.ELLIPSOID,
        (HEAD_SIDE, HEAD_SIDE, HEAD_SIDE),
        SKIN,
        translate(0, 0, HEAD_Z - TORSO_Z),
        (helmet,),
    )
    return Part(
        "torso",
        Shape.BOX,
        (TORSO_DEPTH, TORSO_WIDTH, TORSO_HEIGHT),
        UNIFORM,
        translate(0, FIGURE_Y, TORSO_Z),
        (
            limb("left_leg", Shape.BOX, LEG_LENGTH, translate(0, HIP_OFFSET, hip)),
            limb("right_leg", Shape.BOX, LEG_LENGTH, translate(0, -HIP_OFFSET, hip)),
            limb(
                "left_arm",
                Shape.CYLINDER,
                ARM_LENGTH,
                translate(0, shoulder, arm_z) @ rotate(Axis.X, ARM_SWING_DEGREES),
            ),
            limb(
                "right_arm",
                Shape.CYLINDER,
                ARM_LENGTH,
                translate(0, -shoulder, arm_z) @ rotate(Axis.X, -ARM_SWING_DEGREES),
            ),
            head,
        ),
    )


def scene() -> Model:
    ember = Part(
        "ember",
        Shape.BOX,
        (EMBER_SIDE, EMBER_SIDE, EMBER_SIDE),
        EMBER,
        translate(0, 0, (SIDE + EMBER_SIDE) * HALF),
    )
    return Model(
        parts=(
            Part("box", Shape.BOX, CUBE, STEEL, on_ground(BOX_Y), (ember,)),
            Part("cylinder", Shape.CYLINDER, CUBE, CAMO, on_ground(CYLINDER_Y)),
            Part("ellipsoid", Shape.ELLIPSOID, CUBE, SNOW, on_ground(ELLIPSOID_Y)),
            Part("wedge", Shape.WEDGE, CUBE, BRICK, on_ground(WEDGE_Y)),
            figure(),
        ),
        points=(
            Point("ember", PointKind.FIRE, (0, BOX_Y, SIDE + EMBER_SIDE)),
            Point("cylinder_top", PointKind.MOUNT, (0, CYLINDER_Y, SIDE)),
            Point("ellipsoid_front", PointKind.MUZZLE, (SIDE * HALF, ELLIPSOID_Y, SIDE * HALF)),
            Point("wedge_top", PointKind.SMOKE, (-SIDE * HALF, WEDGE_Y, SIDE)),
        ),
    )


def item() -> Item:
    idle = Animation("idle", (IDLE_FRAME_MS,), loop=True)
    sheet = Sheet(Layer("scene"), idle, (scene(),))
    return Item(NAME, (Variant("default", (sheet,)),))
