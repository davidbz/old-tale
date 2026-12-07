import tempfile
import unittest
from pathlib import Path

from item import write_item
from model import Glow, Paint, Part, PointKind, Ramp, Shape, Transform, flatten
from models import calibration

FIGURE_HEIGHT = 1.8
HALF = 0.5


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
