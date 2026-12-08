import math
import unittest
from collections.abc import Callable

from damage import (
    BEND_LEAST,
    SCORCH_LEAST,
    DamageError,
    Rule,
    bend,
    emit,
    part_names,
    remove,
    scorch,
)
from model import Axis, Model, Paint, Part, Point, PointKind, Ramp, Shape, Weathering, translate

SEED = 5
SEEDS = range(20)
DEGREES = 30
AMOUNT = 0.6
SPREAD = 0.2
HALF = 0.5
DIRT = Weathering(mud=HALF, dust=HALF, rust=HALF, scorch=0, soot=HALF)
PAINT = Paint("paint", Ramp.OLIVE, SEED, DIRT)
STEEL = Paint("steel", Ramp.GREY, SEED, DIRT)
NAMES = ("a", "b", "c")
FIRE = Point("fire", PointKind.FIRE, (1, -1, HALF))


def box(name: str, paint: Paint = PAINT, children: tuple[Part, ...] = ()) -> Part:
    return Part(name, Shape.BOX, (1, 1, 1), paint, translate(1, 0, HALF), children)


def model() -> Model:
    return Model((box("a"), box("b", STEEL), box("c", children=(box("lamp"),))))


def placed(built: Model) -> dict[str, Part]:
    return {part.name: part for part in built.parts}


def scorch_of(part: Part) -> float:
    if not isinstance(part.material, Paint):
        raise TypeError(part.name)
    return part.material.weathering.scorch


def dirt_of(part: Part) -> dict[str, float]:
    if not isinstance(part.material, Paint):
        raise TypeError(part.name)
    return {key: amount for key, amount in part.material.weathering.amounts() if key != "scorch"}


class DamageTest(unittest.TestCase):
    def test_remove_takes_count_of_the_candidates_with_their_children(self) -> None:
        picks = set()
        for seed in SEEDS:
            gone = part_names(model()) - part_names(remove(model(), NAMES, 1, seed))
            picks.add(frozenset(gone - {"lamp"}))
            self.assertEqual(len(gone - {"lamp"}), 1)
            self.assertEqual("lamp" in gone, "c" in gone)
        self.assertEqual(picks, {frozenset({name}) for name in NAMES})
        left = part_names(remove(model(), NAMES, len(NAMES) - 1, SEED))
        self.assertEqual(len(left & set(NAMES)), 1)

    def test_bend_turns_one_candidate_about_its_own_center(self) -> None:
        bent = placed(bend(model(), NAMES, Axis.X, DEGREES, SEED))
        before = placed(model())
        (name,) = [name for name in NAMES if bent[name] != before[name]]
        self.assertEqual(bent[name].transform.translation, before[name].transform.translation)
        _, (_, cos, _), (_, sin, _) = bent[name].transform.rotation
        angle = math.degrees(math.atan2(sin, cos))
        self.assertGreaterEqual(angle, DEGREES * BEND_LEAST)
        self.assertLessEqual(angle, DEGREES)

    def test_scorch_burns_every_part_with_the_paint_and_keeps_the_dirt(self) -> None:
        burnt = scorch(model(), (PAINT.name,), AMOUNT, SEED)
        for part in (part for top in burnt.parts for part in (top, *top.children)):
            self.assertEqual(scorch_of(part) > 0, part.material.name == PAINT.name)
            self.assertEqual(dirt_of(part), {"mud": HALF, "dust": HALF, "rust": HALF, "soot": HALF})
        scorch_a = scorch_of(placed(burnt)["a"])
        self.assertGreaterEqual(scorch_a, AMOUNT * SCORCH_LEAST)
        self.assertLessEqual(scorch_a, AMOUNT)

    def test_emit_adds_the_point_near_where_it_was_asked(self) -> None:
        (point,) = emit(model(), FIRE, SPREAD, SEED).points
        self.assertEqual((point.name, point.kind), (FIRE.name, FIRE.kind))
        for asked, got, spread in zip(FIRE.at, point.at, (SPREAD, SPREAD, 0), strict=True):
            self.assertLessEqual(abs(got - asked), spread)

    def test_the_same_seed_damages_the_same_way(self) -> None:
        def damage(seed: int) -> Model:
            hurt = scorch(bend(model(), NAMES, Axis.Y, DEGREES, seed), (PAINT.name,), AMOUNT, seed)
            return remove(emit(hurt, FIRE, SPREAD, seed), NAMES, 1, seed)

        self.assertEqual(damage(SEED), damage(SEED))
        self.assertNotEqual(damage(SEED), damage(SEED + 1))

    def test_unknown_names_and_bad_counts_are_errors(self) -> None:
        cases: list[tuple[Rule, Callable[[], object]]] = [
            (Rule.NO_PART, lambda: remove(model(), ("a", "hull"), 1, SEED)),
            (Rule.NO_PART, lambda: bend(model(), ("turret",), Axis.Z, DEGREES, SEED)),
            (Rule.NO_PAINT, lambda: scorch(model(), (PAINT.name, "camo"), AMOUNT, SEED)),
            (Rule.COUNT, lambda: remove(model(), NAMES, len(NAMES) + 1, SEED)),
            (Rule.COUNT, lambda: remove(model(), NAMES, 0, SEED)),
            (Rule.COUNT, lambda: remove(model(), NAMES, -1, SEED)),
            (Rule.COUNT, lambda: bend(model(), (), Axis.Z, DEGREES, SEED)),
        ]
        for rule, build in cases:
            with self.subTest(rule=rule.name), self.assertRaises(DamageError) as caught:
                build()
            self.assertEqual(caught.exception.rule, rule)


if __name__ == "__main__":
    unittest.main()
