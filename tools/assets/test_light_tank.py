import itertools
import tempfile
import unittest
from pathlib import Path

from item import write_item
from model import Model, Paint, Part, Point, PointKind, Transform, dot, flatten
from models import light_tank
from sprites import ITEM_KINDS
from tbl import check_schema, parse
from test_calibration import LAYER_ANIMATIONS, MODEL_KINDS, TYPES

SHORTEST_VEHICLE = 4
LONGEST_VEHICLE = 7
HALF = 0.5
QUARTER = 0.25
LINK = "_link_"
SHEETS = {
    "light_tank.pristine.hull.idle": 1,
    "light_tank.pristine.hull.move": 4,
    "light_tank.pristine.turret.idle": 1,
    "light_tank.pristine.turret.fire": 4,
}


def write(directory: str) -> dict[str, bytes]:
    write_item(light_tank.item(), Path(directory))
    return {path.name: path.read_bytes() for path in sorted(Path(directory).iterdir())}


def frames(layer: str, animation: str) -> tuple[Model, ...]:
    pristine = light_tank.item().variants[0]
    return next(
        sheet.frames
        for sheet in pristine.sheets
        if (sheet.layer.name, sheet.animation.name) == (layer, animation)
    )


def placed(model: Model) -> dict[str, Transform]:
    return {part.name: at for part, at in flatten(model.parts)}


def x_extent(part: Part, at: Transform, shift: float) -> list[float]:
    corners = itertools.product(*((-extent * HALF, extent * HALF) for extent in part.size))
    x_row, _, _ = at.rotation
    x, _, _ = at.translation
    return [dot(x_row, corner) + x + shift for corner in corners]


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
            models = write_item(light_tank.item(), Path(tmp))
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

    def test_the_barrel_recoils_and_returns_with_the_muzzle_on_its_tip(self) -> None:
        (idle,) = frames("turret", "idle")
        rest = placed(idle)
        recoils = []
        for frame in frames("turret", "fire"):
            parts = placed(frame)
            self.assertEqual({n for n in rest if rest[n] != parts[n]} - {"barrel"}, set())
            recoils.append(rest["barrel"].translation[0] - parts["barrel"].translation[0])
            barrel = next(part for part, _ in flatten(frame.parts) if part.name == "barrel")
            _, _, length = barrel.size
            muzzle = point(frame, "muzzle")
            self.assertAlmostEqual(muzzle.at[0], parts["barrel"].translation[0] + length * HALF)
            self.assertEqual(muzzle.kind, PointKind.MUZZLE)
        peak = recoils.index(max(recoils))
        self.assertGreater(recoils[peak], 0)
        self.assertEqual(recoils[peak:], sorted(recoils[peak:], reverse=True))
        self.assertLess(recoils[-1], recoils[peak])

    def test_every_paint_is_dirty_and_unscorched(self) -> None:
        for sheet in light_tank.item().variants[0].sheets:
            for frame in sheet.frames:
                for part, _ in flatten(frame.parts):
                    if not isinstance(part.material, Paint):
                        self.fail(part.name)
                    amounts = dict(part.material.weathering.amounts())
                    self.assertEqual(amounts.pop("scorch"), 0, part.name)
                    self.assertTrue(all(amount > 0 for amount in amounts.values()), part.name)

    def test_the_hull_carries_the_turret_mount_and_engine_smoke(self) -> None:
        for hull in frames("hull", "move"):
            kinds = {point.name: point.kind for point in hull.points}
            self.assertEqual(
                kinds, {light_tank.MOUNT: PointKind.MOUNT, "engine_smoke": PointKind.SMOKE}
            )


if __name__ == "__main__":
    unittest.main()
