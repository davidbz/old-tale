import unittest
from collections.abc import Callable

from model import (
    LARGEST_DECIMAL,
    MAX_MATERIALS,
    MAX_PARTS,
    MAX_POINTS,
    MAX_SEED,
    MAX_SHADE,
    Axis,
    Glow,
    Look,
    Model,
    ModelError,
    Paint,
    Part,
    Point,
    PointKind,
    Ramp,
    Rule,
    Shape,
    Transform,
    Weathering,
    rotate,
    translate,
    write_model,
)
from sprites import DIRECTIONS

MOUNT_Z = 1.15
HULL_SIZE = (4.6, 2.4, 1.1)
HULL_LENGTH, _, HULL_HEIGHT = HULL_SIZE
LAMP_SIZE = (0.2, 0.2, 0.1)
SEED = 17
LAMP_SHADE = 6
QUARTER_TURN = 90
HALF = 0.5
TINY = 0.00004
TOO_BIG = 1.5
TILE_LIGHT = 0.62
BINARY_TIE = 1 / 32
LARGEST_WHOLE = int(LARGEST_DECIMAL)

DIRT = Weathering(mud=0.6, dust=0.3, rust=0.2, scorch=0)
CAMO = Paint("hull_paint", Ramp.FACTION, SEED, DIRT, camo=Ramp.OLIVE)
LAMP = Glow("lamp", LAMP_SHADE, SEED)
MOUNT = Point("turret_mount", PointKind.MOUNT, (1 / 3, -TINY, MOUNT_Z))

MODEL_TEXT = """\
[model]
version = 1
ground = -1.15

[material hull_paint]
ramp = faction
pattern = camo
pattern_ramp = olive
seed = 17
mud = 0.6
dust = 0.3
rust = 0.2
scorch = 0
soot = 0

[material lamp]
ramp = fire
pattern = solid
seed = 17
shade = 6

[part hull]
shape = box
size = 4.6 2.4 1.1
transform = 1 0 0 0 0 1 0 0 0 0 1 0.55
material = hull_paint

[part lamp]
shape = cylinder
size = 0.2 0.2 0.1
transform = 0 -1 0 2.3 1 0 0 0 0 0 1 0.55
material = lamp

[point turret_mount]
kind = mount
at = 0.3333 0 1.15
"""


def lamp_on_hull() -> Model:
    lamp_at = translate(HULL_LENGTH * HALF, 0, 0) @ rotate(Axis.Z, QUARTER_TURN)
    lamp = Part("lamp", Shape.CYLINDER, LAMP_SIZE, LAMP, lamp_at)
    hull_at = translate(0, 0, HULL_HEIGHT * HALF)
    hull = Part("hull", Shape.BOX, HULL_SIZE, CAMO, hull_at, (lamp,))
    return Model((hull,), points=(MOUNT,), ground=-MOUNT_Z)


def box(name: str = "hull", material: Paint | Glow = CAMO, size: float = 1) -> Part:
    return Part(name, Shape.BOX, (size, size, size), material)


def paint(ramp: Ramp = Ramp.GREY, seed: int = SEED, camo: Ramp | None = None) -> Paint:
    return Paint("paint", ramp, seed, DIRT, camo)


def weathering(amount: float) -> Weathering:
    return Weathering(mud=0, dust=0, rust=0, scorch=amount)


def crowded(parts: int = 1, materials: int = 1, points: int = 0) -> Model:
    paints = [Paint(f"paint{i}", Ramp.GREY, SEED, DIRT) for i in range(materials)]
    boxes = tuple(box(f"part{i}", paints[i % materials]) for i in range(parts))
    fires = tuple(Point(f"fire{i}", PointKind.FIRE, (0, 0, 0)) for i in range(points))
    return Model(boxes, fires)


class WriteTest(unittest.TestCase):
    def test_writes_the_contract_text(self) -> None:
        self.assertEqual(write_model(lamp_on_hull()), MODEL_TEXT)

    def test_writes_the_same_text_twice(self) -> None:
        self.assertEqual(write_model(lamp_on_hull()), write_model(lamp_on_hull()))

    def test_writes_each_shared_material_once(self) -> None:
        text = write_model(Model((box("a"), box("b"))))
        self.assertEqual(text.count("[material hull_paint]"), 1)

    def test_rounds_exact_binary_ties_half_away_from_zero(self) -> None:
        tie = Point("tie", PointKind.FIRE, (BINARY_TIE, -BINARY_TIE, 0))
        self.assertIn("at = 0.0313 -0.0313 0\n", write_model(Model((box(),), points=(tie,))))

    def test_writes_each_look_key_only_when_it_differs_from_the_default(self) -> None:
        header = "[model]\nversion = 1\nground = -1.15\n"
        tile = Look(directions=1, outline=False, light_scale=TILE_LIGHT)
        looks = [
            (Look(), ""),
            (Look(outline=False), "outline = 0\n"),
            (tile, "directions = 1\noutline = 0\nlight_scale = 0.62\n"),
        ]
        for look, keys in looks:
            with self.subTest(look=look):
                self.assertTrue(write_model(lamp_on_hull(), look).startswith(header + keys + "\n"))

    def test_writes_the_largest_decimals(self) -> None:
        for ground in (LARGEST_WHOLE, -LARGEST_WHOLE):
            self.assertIn(f"ground = {ground}\n", write_model(Model((box(),), ground=ground)))


INVALID: list[tuple[Rule, Callable[[], object]]] = [
    (Rule.NAME, lambda: box("Hull")),
    (Rule.NAME, lambda: box("hull.front")),
    (Rule.NAME, lambda: Point("", PointKind.FIRE, (0, 0, 0))),
    (Rule.NAME, lambda: Glow("lamp light", LAMP_SHADE, SEED)),
    (Rule.NUMBER, lambda: box(size=float("nan"))),
    (Rule.NUMBER, lambda: write_model(Model((box(),), ground=float("inf")))),
    (Rule.NUMBER, lambda: write_model(Model((box(),), ground=LARGEST_WHOLE + 1))),
    (Rule.NUMBER, lambda: write_model(Model((box(),), ground=-LARGEST_WHOLE - 1))),
    (Rule.DUPLICATE, lambda: Model((box(), box()))),
    (Rule.DUPLICATE, lambda: Model((box("a"), box("b", Paint(CAMO.name, Ramp.GREY, SEED, DIRT))))),
    (Rule.DUPLICATE, lambda: Model((box("a"), box("b", Glow(CAMO.name, LAMP_SHADE, SEED))))),
    (Rule.DUPLICATE, lambda: Model((box(),), points=(MOUNT, MOUNT))),
    (Rule.ROTATION, lambda: Transform(rotation=((TOO_BIG, 0, 0), (0, 1, 0), (0, 0, 1)))),
    (Rule.ROTATION, lambda: Transform(rotation=((-1, 0, 0), (0, 1, 0), (0, 0, 1)))),
    (Rule.SEED, lambda: Glow("lamp", LAMP_SHADE, -1)),
    (Rule.SEED, lambda: paint(seed=MAX_SEED + 1)),
    (Rule.WEATHERING, lambda: weathering(TOO_BIG)),
    (Rule.WEATHERING, lambda: weathering(-TINY)),
    (Rule.FIRE_PAINT, lambda: paint(ramp=Ramp.FIRE)),
    (Rule.FIRE_PAINT, lambda: paint(camo=Ramp.FIRE)),
    (Rule.SHADE, lambda: Glow("lamp", MAX_SHADE + 1, SEED)),
    (Rule.SHADE, lambda: Glow("lamp", -1, SEED)),
    (Rule.SIZE, lambda: box(size=0)),
    (Rule.SIZE, lambda: box(size=TINY)),
    (Rule.NO_PARTS, lambda: Model(())),
    (Rule.FULL, lambda: crowded(parts=MAX_PARTS + 1)),
    (Rule.FULL, lambda: crowded(parts=MAX_MATERIALS + 1, materials=MAX_MATERIALS + 1)),
    (Rule.FULL, lambda: crowded(points=MAX_POINTS + 1)),
    (Rule.LOOK, lambda: Look(directions=0)),
    (Rule.LOOK, lambda: Look(directions=DIRECTIONS // 2)),
    (Rule.LOOK, lambda: Look(light_scale=TOO_BIG)),
    (Rule.LOOK, lambda: Look(light_scale=-TINY)),
]


class ValidationTest(unittest.TestCase):
    def test_every_rule_raises(self) -> None:
        for rule, build in INVALID:
            with self.subTest(rule=rule.name):
                with self.assertRaises(ModelError) as caught:
                    build()
                self.assertEqual(caught.exception.rule, rule)

    def test_every_rule_has_a_case(self) -> None:
        self.assertEqual({rule for rule, _ in INVALID}, set(Rule))

    def test_accepts_the_edges_of_each_range(self) -> None:
        Glow("lamp", 0, 0)
        Glow("lamp", MAX_SHADE, MAX_SEED)
        weathering(1)
        crowded(MAX_PARTS, MAX_MATERIALS, MAX_POINTS)
        Look(directions=1, light_scale=0)
        Look(light_scale=1)
        rotate(Axis.Y, QUARTER_TURN) @ rotate(Axis.X, -QUARTER_TURN)


if __name__ == "__main__":
    unittest.main()
