import tempfile
import unittest
from collections.abc import Callable
from pathlib import Path

from item import write_item
from model import Glow, Paint, Part, PointKind, Ramp, Shape, Transform, flatten
from models import calibration
from tbl import Kind, check_schema, parse, read_decimal, read_integer, read_name

FIGURE_HEIGHT = 1.8
HALF = 0.5
VECTOR = 3
MATRIX = 12
WEATHERING = frozenset({"mud", "dust", "rust", "scorch"})

MODEL_KINDS = {
    "model": Kind(named=False, required=frozenset({"version", "ground"})),
    "material": Kind(
        named=True,
        required=frozenset({"ramp", "pattern", "seed"}),
        optional=frozenset({"pattern_ramp", "shade"}) | WEATHERING,
    ),
    "part": Kind(named=True, required=frozenset({"shape", "size", "transform", "material"})),
    "point": Kind(named=True, required=frozenset({"kind", "at"})),
}
ITEM_KINDS = {
    "item": Kind(named=False, required=frozenset({"version", "variants"})),
    "layer": Kind(named=True, required=frozenset({"parent"}), optional=frozenset({"mount"})),
    "variant": Kind(named=True, any_key=True),
    "animation": Kind(named=True, required=frozenset({"frame_ms", "loop"})),
}
TYPES: dict[str, tuple[Callable[[str], object], int | None]] = {
    "version": (read_integer, 1),
    "ground": (read_decimal, 1),
    "ramp": (read_name, 1),
    "pattern": (read_name, 1),
    "pattern_ramp": (read_name, 1),
    "seed": (read_integer, 1),
    "shade": (read_integer, 1),
    "shape": (read_name, 1),
    "size": (read_decimal, VECTOR),
    "transform": (read_decimal, MATRIX),
    "material": (read_name, 1),
    "kind": (read_name, 1),
    "at": (read_decimal, VECTOR),
    "variants": (read_name, None),
    "parent": (read_name, 1),
    "mount": (read_name, 1),
    "frame_ms": (read_integer, None),
    "loop": (read_integer, 1),
    "mud": (read_decimal, 1),
    "dust": (read_decimal, 1),
    "rust": (read_decimal, 1),
    "scorch": (read_decimal, 1),
}
LAYER_ANIMATIONS = (read_name, None)


def top(part: Part, at: Transform) -> float:
    _, _, z = at.translation
    _, _, height = part.size
    return z + height * HALF


def write(directory: str) -> dict[str, bytes]:
    write_item(calibration.item(), Path(directory))
    return {path.name: path.read_bytes() for path in sorted(Path(directory).iterdir())}


class CalibrationTest(unittest.TestCase):
    def test_writes_one_sheet_the_same_way_twice(self) -> None:
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            files = write(first)
            self.assertEqual(files, write(second))
            self.assertEqual(
                set(files), {"calibration.item", "calibration.default.scene.idle.00.model"}
            )

    def test_files_parse_back_with_the_contract_s_sections_keys_and_types(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            for name, data in write(tmp).items():
                sections = parse(data)
                check_schema(sections, ITEM_KINDS if name.endswith(".item") else MODEL_KINDS)
                for section in sections:
                    for key in section.fields:
                        read, count = LAYER_ANIMATIONS if section.kind == "variant" else TYPES[key]
                        self.assertTrue(section.values(key, read, count), f"{name} {key}")

    def test_uses_every_ramp_pattern_weathering_shape_and_point_kind(self) -> None:
        model = calibration.item().variants[0].sheets[0].frames[0]
        parts = [part for part, _ in flatten(model.parts)]
        paints = [part.material for part in parts if isinstance(part.material, Paint)]
        ramps = {p.ramp for p in paints} | {p.camo for p in paints if p.camo}
        self.assertEqual(ramps | {Ramp.FIRE}, set(Ramp))
        self.assertTrue(any(isinstance(part.material, Glow) for part in parts))
        self.assertTrue(any(p.camo is None for p in paints))
        for key, _ in paints[0].weathering.amounts():
            self.assertTrue(any(dict(p.weathering.amounts())[key] > 0 for p in paints), key)
        self.assertEqual({part.shape for part in parts}, set(Shape))
        self.assertEqual({point.kind for point in model.points}, set(PointKind))

    def test_figure_is_1_8_m_tall(self) -> None:
        tops = [top(part, at) for part, at in flatten([calibration.figure()])]
        self.assertAlmostEqual(max(tops), FIGURE_HEIGHT)


if __name__ == "__main__":
    unittest.main()
