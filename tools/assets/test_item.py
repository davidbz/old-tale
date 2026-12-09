import tempfile
import unittest
from collections.abc import Callable
from pathlib import Path

from item import (
    MAX_LIST,
    Animation,
    Item,
    ItemError,
    Layer,
    Rule,
    Sheet,
    Variant,
    write_item,
    write_manifest,
)
from model import (
    Look,
    Model,
    ModelError,
    Paint,
    Part,
    Point,
    PointKind,
    Ramp,
    Shape,
    Vec3,
    Weathering,
)
from model import Rule as ModelRule

MOUNT_Z = 1.15
OTHER_Z = 1
FRAME_MS = 100
FIRE_FRAME_MS = (40, 60, 80, 120)
HALF = 0.5
TINY = 0.00004

PAINT = Paint("paint", Ramp.OLIVE, 1, Weathering(mud=HALF, dust=HALF, rust=0, scorch=0))
HULL = Layer("hull")
TURRET = Layer("turret", HULL, "turret_mount")
WRECK = Layer("wreck")
IDLE = Animation("idle", (FRAME_MS,), loop=True)
MOVE = Animation("move", (FRAME_MS, FRAME_MS), loop=True)
FIRE = Animation("fire", FIRE_FRAME_MS, loop=False)
TURRET_MOUNT = Point("turret_mount", PointKind.MOUNT, (0, 0, MOUNT_Z))

MANIFEST_TEXT = """\
[item]
version = 1
variants = pristine wreck

[layer hull]
parent = none

[layer turret]
parent = hull
mount = turret_mount

[layer wreck]
parent = none

[variant pristine]
hull = idle move
turret = idle fire

[variant wreck]
wreck = idle

[animation idle]
frame_ms = 100
loop = 1

[animation fire]
frame_ms = 40 60 80 120
loop = 0

[animation move]
frame_ms = 100 100
loop = 1
"""


def hull(mount: Point | None = TURRET_MOUNT) -> Model:
    return Model((Part("hull", Shape.BOX, (1, 1, 1), PAINT),), points=(mount,) if mount else ())


def turret(ground: float = -MOUNT_Z) -> Model:
    return Model((Part("turret", Shape.BOX, (1, 1, 1), PAINT),), ground=ground)


def sheet(layer: Layer, animation: Animation, frame: Model) -> Sheet:
    return Sheet(layer, animation, (frame,) * len(animation.frame_ms))


def tank(*sheets: Sheet) -> Item:
    return Item("tank", (Variant("pristine", sheets),))


HULL_FRAME = hull()
TURRET_FRAME = turret()


def hull_and_turret(hull_frame: Model = HULL_FRAME, turret_frame: Model = TURRET_FRAME) -> Item:
    return tank(sheet(HULL, IDLE, hull_frame), sheet(TURRET, IDLE, turret_frame))


def contract_example() -> Item:
    pristine = (
        sheet(TURRET, IDLE, turret()),
        sheet(HULL, IDLE, hull()),
        sheet(TURRET, FIRE, turret()),
        sheet(HULL, MOVE, hull()),
    )
    wreck = (sheet(WRECK, IDLE, hull(None)),)
    return Item("tank", (Variant("pristine", pristine), Variant("wreck", wreck)))


def mount_moves(at: Vec3) -> Item:
    frames = (hull(), hull(Point("turret_mount", PointKind.MOUNT, at)))
    return tank(Sheet(HULL, MOVE, frames), sheet(TURRET, IDLE, turret()))


def variants(count: int) -> tuple[Variant, ...]:
    return tuple(Variant(f"v{i}", (sheet(HULL, IDLE, hull()),)) for i in range(count))


def hull_sheets(count: int) -> list[Sheet]:
    return [sheet(HULL, Animation(f"a{i}", (FRAME_MS,), loop=True), hull()) for i in range(count)]


def read_tree(root: Path) -> dict[str, bytes]:
    return {path.name: path.read_bytes() for path in sorted(root.iterdir())}


class WriteTest(unittest.TestCase):
    def test_writes_the_contract_text(self) -> None:
        self.assertEqual(write_manifest(contract_example()), MANIFEST_TEXT)

    def test_writes_the_manifest_and_each_sheet_s_models_in_frame_order(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            models = write_item(contract_example(), Path(tmp))
            self.assertEqual((Path(tmp) / "tank.item").read_text(), MANIFEST_TEXT)
            fire = [path.name for path in models["tank.pristine.turret.fire"]]
            self.assertEqual(
                fire, [f"tank.pristine.turret.fire.0{i}.model" for i in range(len(FIRE_FRAME_MS))]
            )
            self.assertEqual(
                sorted(models),
                [
                    "tank.pristine.hull.idle",
                    "tank.pristine.hull.move",
                    "tank.pristine.turret.fire",
                    "tank.pristine.turret.idle",
                    "tank.wreck.wreck.idle",
                ],
            )
            self.assertTrue(all(path.is_file() for paths in models.values() for path in paths))

    def test_writes_the_item_s_look_into_every_model(self) -> None:
        look = Look(directions=1, outline=False)
        item = Item("tank", contract_example().variants, look)
        with tempfile.TemporaryDirectory() as tmp:
            models = write_item(item, Path(tmp))
            texts = [path.read_text() for paths in models.values() for path in paths]
            self.assertTrue(all("\ndirections = 1\noutline = 0\n\n" in text for text in texts))

    def test_writes_the_same_bytes_twice(self) -> None:
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            write_item(contract_example(), Path(first))
            write_item(contract_example(), Path(second))
            self.assertEqual(read_tree(Path(first)), read_tree(Path(second)))


INVALID: list[tuple[Rule | ModelRule, Callable[[], object]]] = [
    (ModelRule.NAME, lambda: Layer("turret", HULL, "Mount")),
    (ModelRule.NAME, lambda: Item("", (Variant("pristine", (sheet(HULL, IDLE, hull()),)),))),
    (ModelRule.DUPLICATE, lambda: tank(sheet(HULL, IDLE, hull()), sheet(HULL, IDLE, hull()))),
    (ModelRule.DUPLICATE, lambda: Item("tank", (Variant("v", (sheet(HULL, IDLE, hull()),)),) * 2)),
    (
        ModelRule.DUPLICATE,
        lambda: tank(
            sheet(HULL, IDLE, hull()), sheet(HULL, Animation("idle", (1,), loop=False), hull())
        ),
    ),
    (
        ModelRule.DUPLICATE,
        lambda: tank(
            sheet(HULL, IDLE, hull()),
            sheet(TURRET, IDLE, turret()),
            sheet(Layer("turret"), MOVE, hull(None)),
        ),
    ),
    (Rule.NONE_LAYER, lambda: Layer("none")),
    (Rule.MOUNT, lambda: Layer("turret", HULL)),
    (Rule.MOUNT, lambda: Layer("hull", mount="turret_mount")),
    (Rule.FRAME_MS, lambda: Animation("idle", (), loop=True)),
    (Rule.FRAME_MS, lambda: Animation("idle", (FRAME_MS, 0), loop=True)),
    (Rule.LIST, lambda: Animation("idle", (FRAME_MS,) * (MAX_LIST + 1), loop=True)),
    (Rule.LIST, lambda: Item("tank", variants(MAX_LIST + 1))),
    (Rule.LIST, lambda: tank(*hull_sheets(MAX_LIST + 1))),
    (Rule.FRAME_COUNT, lambda: Sheet(HULL, IDLE, (hull(), hull()))),
    (Rule.NO_SHEETS, lambda: Variant("pristine", ())),
    (Rule.NO_VARIANTS, lambda: Item("tank", ())),
    (Rule.ROOT_GROUND, lambda: tank(sheet(HULL, IDLE, turret()))),
    (Rule.NO_PARENT, lambda: tank(sheet(TURRET, IDLE, turret()))),
    (Rule.NO_MOUNT, lambda: hull_and_turret(hull(None))),
    (
        Rule.NO_MOUNT,
        lambda: hull_and_turret(hull(Point("turret_mount", PointKind.SMOKE, (0, 0, MOUNT_Z)))),
    ),
    (Rule.MOUNT_MOVES, lambda: mount_moves((HALF, 0, MOUNT_Z))),
    (Rule.MOUNT_MOVES, lambda: mount_moves((0, HALF, MOUNT_Z))),
    (Rule.MOUNT_MOVES, lambda: mount_moves((0, 0, OTHER_Z))),
    (
        Rule.MOUNT_MOVES,
        lambda: tank(
            sheet(HULL, IDLE, hull()),
            sheet(HULL, MOVE, hull(Point("turret_mount", PointKind.MOUNT, (0, 0, OTHER_Z)))),
            sheet(TURRET, IDLE, turret()),
        ),
    ),
    (Rule.GROUND, lambda: hull_and_turret(turret_frame=turret(-OTHER_Z))),
]


class ValidationTest(unittest.TestCase):
    def test_every_rule_raises(self) -> None:
        for rule, build in INVALID:
            with self.subTest(rule=rule.name):
                try:
                    build()
                except (ModelError, ItemError) as error:
                    self.assertEqual(error.rule, rule)
                    continue
                self.fail(f"built a case of {rule.name}")

    def test_every_rule_has_a_case(self) -> None:
        self.assertEqual({rule for rule, _ in INVALID if isinstance(rule, Rule)}, set(Rule))

    def test_accepts_a_turret_on_its_mount(self) -> None:
        hull_and_turret()
        contract_example()
        mount_moves((TINY, -TINY, MOUNT_Z + TINY))

    def test_accepts_full_lists(self) -> None:
        Animation("idle", (FRAME_MS,) * MAX_LIST, loop=True)
        Item("tank", variants(MAX_LIST))
        tank(*hull_sheets(MAX_LIST))


if __name__ == "__main__":
    unittest.main()
