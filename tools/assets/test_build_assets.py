import tempfile
import unittest
from pathlib import Path

from build_assets import ITEMS, plan
from test_light_tank import SHEETS
from test_terrain import TERRAINS

TERRAIN_SHEETS = [f"terrain.{terrain}.tile.alternates" for terrain in TERRAINS]


class PlanTest(unittest.TestCase):
    def setUp(self) -> None:
        self.out = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.runs = plan([item() for item in ITEMS], self.out)

    def test_traces_every_sheet_of_every_item_in_registry_order(self) -> None:
        names = [run[1] for run in self.runs]
        self.assertEqual(names[0], "calibration.default.scene.idle")
        self.assertEqual(names[1:], [*SHEETS, *TERRAIN_SHEETS])

    def test_gives_each_sheet_its_item_folder_and_models_in_frame_order(self) -> None:
        tank = {run[1]: run for run in self.runs if run[1].startswith("light_tank.")}
        for sheet, count in SHEETS.items():
            folder, name, *models = tank[sheet]
            self.assertEqual(folder, "sprites/light_tank")
            frames = [f"models/light_tank/{name}.{frame:02d}.model" for frame in range(count)]
            self.assertEqual(models, frames)
            self.assertTrue(all((self.out / model).is_file() for model in models), sheet)

    def test_puts_each_manifest_next_to_its_sprites(self) -> None:
        for item in ("calibration", "light_tank", "terrain"):
            written = self.out / "models" / item / f"{item}.item"
            copied = self.out / "sprites" / item / f"{item}.item"
            self.assertEqual(copied.read_bytes(), written.read_bytes())


if __name__ == "__main__":
    unittest.main()
