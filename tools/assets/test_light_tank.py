import functools
import itertools
import math
import tempfile
import unittest
from pathlib import Path

from item import Item, Variant, write_item
from model import Model, Paint, Part, Point, PointKind, Ramp, Transform, dot, flatten
from models import light_tank
from sprites import ITEM_KINDS
from tbl import check_schema, parse
from test_calibration import LAYER_ANIMATIONS, MODEL_KINDS, TYPES

SHORTEST_VEHICLE = 4
LONGEST_VEHICLE = 7
HALF = 0.5
QUARTER = 0.25
LINK = "_link_"
LAYER_SHEETS = (
    ("hull", "idle", 1),
    ("hull", "move", 4),
    ("turret", "idle", 1),
    ("turret", "fire", 4),
)
SHEETS = {
    **{
        f"light_tank.{variant}.{layer}.{animation}": count
        for variant in ("pristine", "damaged", "heavily_damaged")
        for layer, animation, count in LAYER_SHEETS
    },
    "light_tank.wreck.wreck.idle": 1,
}
FENDERS = {f"{side}_{end}_fender" for side in ("left", "right") for end in ("front", "rear")}
SKIRTS = {"left_skirt", "right_skirt"}
TOOLS = {"shovel"}
GUN_TIP = {"barrel", "muzzle_brake"}
GUN_PARTS = GUN_TIP | {"recoil_sleeve"}
EMITTERS = {PointKind.FIRE, PointKind.SMOKE}
GROUND_SLACK = 0.001
LEFT_BELT = {"left_track", "left_track_front"} | {
    f"left_link_{i + 1}" for i in range(light_tank.LINKS)
}
WHEELS_A_SIDE = 4
ROAD_WHEELS = {
    f"{side}_road_wheel_{i + 1}" for side in ("left", "right") for i in range(WHEELS_A_SIDE)
}
HUBS = {f"{side}_{hub}" for side in ("left", "right") for hub in ("sprocket", "idler")}
THROWN_YAW_DEGREES = 90
SOOTED = {"engine_deck", "engine_grille", "driver_hatch", "cupola", "cupola_hatch", "muffler"}
STEEL_PAINTS = {"track", "link", "running_gear"}
SOOT_SUFFIX = "_soot"
HANG_DEGREES = 5
HULL_PAINTS = {light_tank.HULL_PAINT.name, light_tank.GLACIS_PAINT.name}


def write(directory: str) -> dict[str, bytes]:
    write_item(light_tank.item(), Path(directory))
    return {path.name: path.read_bytes() for path in sorted(Path(directory).iterdir())}


@functools.cache
def tank() -> Item:
    return light_tank.item()


def variant(name: str) -> Variant:
    return next(variant for variant in tank().variants if variant.name == name)


def frames(layer: str, animation: str, name: str = "pristine") -> tuple[Model, ...]:
    return next(
        sheet.frames
        for sheet in variant(name).sheets
        if (sheet.layer.name, sheet.animation.name) == (layer, animation)
    )


def layer_frames(layer: str, name: str) -> list[Model]:
    animations = [animation for sheet_layer, animation, _ in LAYER_SHEETS if sheet_layer == layer]
    return [frame for animation in animations for frame in frames(layer, animation, name)]


def by_name(model: Model) -> dict[str, Part]:
    return {part.name: part for part, _ in flatten(model.parts)}


def paint(part: Part) -> Paint:
    if not isinstance(part.material, Paint):
        raise TypeError(part.name)
    return part.material


def dirt(part: Part) -> list[tuple[str, float]]:
    return [(key, amount) for key, amount in paint(part).weathering.amounts() if key != "scorch"]


def changes(before: Model, after: Model) -> tuple[set[str], set[str], set[str], set[str]]:
    old, new = by_name(before), by_name(after)
    kept = old.keys() & new.keys()
    return (
        old.keys() - new.keys(),
        new.keys() - old.keys(),
        {name for name in kept if old[name].transform != new[name].transform},
        {name for name in kept if old[name].material != new[name].material},
    )


def over(point: Point, part: Part) -> bool:
    spots = zip(point.at, part.transform.translation, part.size, strict=True)
    x, y, _ = (abs(at - center) <= extent * HALF for at, center, extent in spots)
    return x and y


def placed(model: Model) -> dict[str, Transform]:
    return {part.name: at for part, at in flatten(model.parts)}


def x_extent(part: Part, at: Transform, shift: float) -> list[float]:
    corners = itertools.product(*((-extent * HALF, extent * HALF) for extent in part.size))
    x_row, _, _ = at.rotation
    x, _, _ = at.translation
    return [dot(x_row, corner) + x + shift for corner in corners]


def painted_with(model: Model, paints: set[str]) -> set[str]:
    return {name for name, part in by_name(model).items() if paint(part).name in paints}


def lowest(part: Part, at: Transform) -> float:
    corners = itertools.product(*((-extent * HALF, extent * HALF) for extent in part.size))
    _, _, z_row = at.rotation
    _, _, z = at.translation
    return min(dot(z_row, corner) + z for corner in corners)


def point(model: Model, name: str) -> Point:
    found = model.point(name)
    if found is None:
        raise AssertionError(name)
    return found


class LightTankTest(unittest.TestCase):
    def test_writes_every_sheet_and_frame_the_same_way_twice(self) -> None:
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            files = write(first)
            self.assertEqual(files, write(second))
        with tempfile.TemporaryDirectory() as tmp:
            models = write_item(tank(), Path(tmp))
            self.assertEqual({name: len(paths) for name, paths in models.items()}, SHEETS)

    def test_files_parse_back_with_the_contract_s_sections_keys_and_types(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            for name, data in write(tmp).items():
                sections = parse(data)
                check_schema(sections, ITEM_KINDS if name.endswith(".item") else MODEL_KINDS)
                for section in sections:
                    for key in section.fields:
                        read, count = LAYER_ANIMATIONS if section.kind == "variant" else TYPES[key]
                        self.assertTrue(section.values(key, read, count), f"{name} {key}")

    def test_is_as_long_as_a_vehicle_with_and_without_its_gun(self) -> None:
        (hull,) = frames("hull", "idle")
        (turret,) = frames("turret", "idle")
        mount_x, _, _ = point(hull, light_tank.MOUNT).at
        hull_xs = [x for part, at in flatten(hull.parts) for x in x_extent(part, at, 0)]
        gun_xs = [x for part, at in flatten(turret.parts) for x in x_extent(part, at, mount_x)]
        for xs in (hull_xs, hull_xs + gun_xs):
            self.assertGreaterEqual(max(xs) - min(xs), SHORTEST_VEHICLE)
            self.assertLessEqual(max(xs) - min(xs), LONGEST_VEHICLE)

    def test_track_links_shift_a_quarter_of_their_spacing_each_frame(self) -> None:
        moves = [placed(frame) for frame in frames("hull", "move")]
        first_x = sorted(
            at.translation[0] for name, at in moves[0].items() if "left" + LINK in name
        )
        spacing = first_x[1] - first_x[0]
        for before, after in itertools.pairwise(moves):
            moved = {name for name in before if before[name] != after[name]}
            self.assertEqual(moved, {name for name in before if LINK in name})
            for name in moved:
                self.assertEqual(before[name].rotation, after[name].rotation)
                expected = (spacing * QUARTER, 0, 0)
                moves_by = zip(
                    before[name].translation, after[name].translation, expected, strict=True
                )
                for start, end, shift in moves_by:
                    self.assertAlmostEqual(end - start, shift)

    def test_the_barrel_and_brake_recoil_and_return_with_the_muzzle_on_their_tip(self) -> None:
        (idle,) = frames("turret", "idle")
        rest = placed(idle)
        recoils = []
        for frame in frames("turret", "fire"):
            parts = placed(frame)
            self.assertEqual({n for n in rest if rest[n] != parts[n]} - GUN_TIP, set())
            recoils.append(rest["barrel"].translation[0] - parts["barrel"].translation[0])
            muzzle = point(frame, "muzzle")
            for name in GUN_TIP:
                tip = next(part for part, _ in flatten(frame.parts) if part.name == name)
                _, _, length = tip.size
                self.assertAlmostEqual(muzzle.at[0], parts[name].translation[0] + length * HALF)
            self.assertEqual(muzzle.kind, PointKind.MUZZLE)
        peak = recoils.index(max(recoils))
        self.assertGreater(recoils[peak], 0)
        self.assertEqual(recoils[peak:], sorted(recoils[peak:], reverse=True))
        self.assertLess(recoils[-1], recoils[peak])

    def test_every_paint_is_dirty_unscorched_and_unsooted(self) -> None:
        for sheet in variant("pristine").sheets:
            for frame in sheet.frames:
                for part, _ in flatten(frame.parts):
                    if not isinstance(part.material, Paint):
                        self.fail(part.name)
                    amounts = dict(part.material.weathering.amounts())
                    self.assertEqual(amounts.pop("scorch"), 0, part.name)
                    self.assertEqual(amounts.pop("soot"), 0, part.name)
                    if part.name in GUN_PARTS:
                        self.assertEqual(amounts.pop("rust"), 0, part.name)
                    self.assertTrue(all(amount > 0 for amount in amounts.values()), part.name)

    def test_the_hull_carries_the_turret_mount_and_engine_smoke(self) -> None:
        for hull in frames("hull", "move"):
            kinds = {point.name: point.kind for point in hull.points}
            self.assertEqual(
                kinds, {light_tank.MOUNT: PointKind.MOUNT, "engine_smoke": PointKind.SMOKE}
            )


class LightTankDamageTest(unittest.TestCase):
    def test_damaged_loses_a_fender_bends_another_hangs_a_skirt_and_scorches_the_turret(
        self,
    ) -> None:
        picks = set()
        for before, after in zip(
            layer_frames("hull", "pristine"), layer_frames("hull", "damaged"), strict=True
        ):
            removed, added, moved, repainted = changes(before, after)
            self.assertEqual((len(removed), len(removed & FENDERS), added), (1, 1, set()))
            self.assertEqual((len(moved & FENDERS), len(moved & SKIRTS)), (1, 1))
            self.assertEqual(moved - FENDERS - SKIRTS, set())
            (skirt,) = moved & SKIRTS
            self.assert_hangs(by_name(before)[skirt], by_name(after)[skirt])
            self.assertEqual(repainted, painted_with(before, HULL_PAINTS) - removed)
            self.assert_scorched(before, after, repainted)
            self.assertEqual(after.points, before.points)
            picks.add((frozenset(removed), frozenset(moved)))
        self.assertEqual(len(picks), 1)
        for before, after in zip(
            layer_frames("turret", "pristine"), layer_frames("turret", "damaged"), strict=True
        ):
            removed, added, moved, repainted = changes(before, after)
            self.assertEqual((removed, added, moved), (set(), set(), set()))
            self.assertEqual(repainted, painted_with(before, {light_tank.TURRET_PAINT.name}))
            self.assert_scorched(before, after, repainted)

    def assert_hangs(self, before: Part, after: Part) -> None:
        (_, _, old_tilt), _, _ = before.transform.rotation
        (_, _, new_tilt), _, _ = after.transform.rotation
        hang = math.degrees(math.asin(new_tilt) - math.asin(old_tilt))
        self.assertGreaterEqual(abs(hang), HANG_DEGREES)

    def assert_scorched(self, before: Model, after: Model, names: set[str]) -> None:
        old, new = by_name(before), by_name(after)
        for name in names:
            self.assertGreater(paint(new[name]).weathering.scorch, 0, name)
            self.assertEqual(dirt(new[name]), dirt(old[name]), name)

    def test_heavily_damaged_scorches_more_loses_tools_and_a_skirt_and_burns(self) -> None:
        for before, after in zip(
            layer_frames("hull", "damaged"), layer_frames("hull", "heavily_damaged"), strict=True
        ):
            removed, added, moved, repainted = changes(before, after)
            self.assertEqual(len(removed & SKIRTS), 1)
            self.assertEqual(removed - SKIRTS, TOOLS)
            self.assertEqual((added, moved), (set(), set()))
            self.assertIn("glacis", repainted)
            self.assert_scorched_more(before, after, repainted)
            emitters = set(after.points) - set(before.points)
            self.assertLessEqual(set(before.points), set(after.points))
            self.assertEqual({point.kind for point in emitters}, EMITTERS)
            (fire,) = [point for point in emitters if point.kind == PointKind.FIRE]
            self.assertTrue(over(fire, by_name(after)["engine_deck"]))
        for before, after in zip(
            layer_frames("turret", "damaged"),
            layer_frames("turret", "heavily_damaged"),
            strict=True,
        ):
            removed, added, moved, repainted = changes(before, after)
            self.assertEqual((removed, added, moved), (set(), set(), set()))
            self.assert_scorched_more(before, after, repainted)
            self.assertEqual(after.points, before.points)

    def assert_scorched_more(self, before: Model, after: Model, names: set[str]) -> None:
        old, new = by_name(before), by_name(after)
        for name in names:
            self.assertGreater(
                paint(new[name]).weathering.scorch, paint(old[name]).weathering.scorch
            )
            self.assertEqual(dirt(new[name]), dirt(old[name]))

    def test_the_wreck_throws_its_turret_and_a_track_but_keeps_its_wheels(self) -> None:
        (sheet,) = variant("wreck").sheets
        self.assertEqual((sheet.layer.name, sheet.layer.parent), ("wreck", None))
        self.assertEqual((sheet.animation.name, len(sheet.frames)), ("idle", 1))
        (wreck,) = sheet.frames
        (pristine,) = frames("hull", "idle")
        (hull,) = frames("hull", "idle", "heavily_damaged")
        (turret,) = frames("turret", "idle", "heavily_damaged")
        wreck_parts = placed(wreck)
        lying = by_name(wreck)
        for name in by_name(turret):
            self.assertLess(wreck_parts[name].translation[0], light_tank.HULL_REAR_X, name)
            self.assertGreaterEqual(lowest(lying[name], wreck_parts[name]), -GROUND_SLACK, name)
        for wheel in range(1, WHEELS_A_SIDE + 1):
            left = wreck_parts[f"left_road_wheel_{wheel}"].translation[2]
            self.assertLess(left, wreck_parts[f"right_road_wheel_{wheel}"].translation[2])
        (forward, _, _), (sideways, _, _), (_, rolled, _) = wreck_parts["turret"].rotation
        yaw = math.degrees(math.atan2(sideways, forward))
        self.assertGreaterEqual(abs(yaw), THROWN_YAW_DEGREES)
        self.assertGreater(math.degrees(math.asin(rolled)), 0)
        names = set(wreck_parts)
        heavy_lost = set(by_name(pristine)) - set(by_name(hull))
        self.assertEqual(set(by_name(pristine)) - names, LEFT_BELT | SKIRTS | heavy_lost)
        self.assertLessEqual(ROAD_WHEELS | HUBS, names)
        self.assertEqual(names - set(by_name(hull)) - set(by_name(turret)), {"thrown_track"})
        self.assertEqual({point.kind for point in wreck.points}, EMITTERS)

    def test_the_wreck_is_rust_with_steel_running_gear_and_soot_only_on_deck_and_hatches(
        self,
    ) -> None:
        (wreck,) = frames("wreck", "idle", "wreck")
        for name, part in by_name(wreck).items():
            burnt = paint(part)
            steel = burnt.name.removesuffix(SOOT_SUFFIX) in STEEL_PAINTS
            self.assertEqual(burnt.ramp, Ramp.GREY if steel else Ramp.RUST, name)
            self.assertIsNone(burnt.camo, name)
            self.assertEqual(burnt.weathering.scorch, 0, name)
            self.assertEqual(burnt.weathering.soot > 0, name in SOOTED, name)
            if steel:
                self.assertGreater(burnt.weathering.rust, 0, name)


if __name__ == "__main__":
    unittest.main()
