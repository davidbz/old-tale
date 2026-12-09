import tempfile
import unittest
from pathlib import Path

from item import write_item
from model import IDENTITY, Paint, Part, Ramp, Shape, Weathering, translate, write_model
from models.terrain import FRAMES, TileError, item, tile
from tbl import named, parse

TERRAIN_TABLE = Path(__file__).resolve().parents[2] / "data" / "terrain.tbl"
TERRAINS = list(named(parse(TERRAIN_TABLE.read_bytes()), "terrain"))
PAINT = Paint("paint", Ramp.MUD, 1, Weathering(mud=0, dust=0, rust=0, scorch=0))
TILE_HEADER = (
    "[model]\nversion = 1\nground = 0\ndirections = 1\noutline = 0\nlight_scale = 0.62\n\n"
)
FULL_LENGTH = 4.0
NEAR_TOP_CORNER = 1.8
POST_SIDE = 0.1
LOW = 0.1
TALL = 1.0


def post(height: float, name: str = "post") -> Part:
    at = translate(NEAR_TOP_CORNER, NEAR_TOP_CORNER, height / 2)
    return Part(name, Shape.BOX, (POST_SIDE, POST_SIDE, height), PAINT, at)


class TerrainTest(unittest.TestCase):
    def test_has_one_variant_per_terrain_of_the_terrain_table(self) -> None:
        self.assertEqual([variant.name for variant in item().variants], TERRAINS)

    def test_draws_every_frame_in_one_direction_without_outline_in_ground_light(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            models = write_item(item(), Path(tmp))
            texts = [path.read_text() for paths in models.values() for path in paths]
        self.assertEqual(len(texts), len(TERRAINS) * FRAMES)
        self.assertTrue(all(text.startswith(TILE_HEADER) for text in texts))

    def test_each_terrain_has_distinct_alternates(self) -> None:
        for variant in item().variants:
            with self.subTest(terrain=variant.name):
                (sheet,) = variant.sheets
                self.assertEqual(len({write_model(frame) for frame in sheet.frames}), FRAMES)


class DiamondTest(unittest.TestCase):
    def test_puts_the_slab_under_features_inside_the_diamond(self) -> None:
        model = tile(PAINT, [post(LOW)])
        self.assertEqual([part.name for part in model.parts], ["slab", "post"])

    def test_rejects_a_ridge_that_runs_the_tile_s_full_length(self) -> None:
        ridge = Part("ridge", Shape.BOX, (LOW, FULL_LENGTH, LOW), PAINT, IDENTITY)
        with self.assertRaises(TileError) as caught:
            tile(PAINT, [ridge])
        self.assertEqual(caught.exception.part, "ridge")

    def test_rejects_a_feature_whose_height_rises_past_the_edge(self) -> None:
        with self.assertRaises(TileError) as caught:
            tile(PAINT, [post(TALL)])
        self.assertEqual(caught.exception.part, "post")

    def test_rejects_a_child_part_past_the_edge(self) -> None:
        base = Part("base", Shape.BOX, (LOW, LOW, LOW), PAINT, IDENTITY, (post(TALL, "mast"),))
        with self.assertRaises(TileError) as caught:
            tile(PAINT, [base])
        self.assertEqual(caught.exception.part, "mast")


if __name__ == "__main__":
    unittest.main()
