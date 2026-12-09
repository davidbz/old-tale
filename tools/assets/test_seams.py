import tempfile
import unittest
from pathlib import Path

from seams import NotATileError, Seams, diamond, item_tiles, seams
from sprites import read_item, read_palette
from test_palette import PALETTE
from test_sprites import ANCHOR, CELL, SHEETS, write_item

TILE_WIDTH = 64
TILE_HEIGHT = 32
ROW_GROWTH = 4
FRAMES = 16

TILES = [diamond()] * FRAMES
CENTER = (0, 0)
TOP_CORNER = (0, -TILE_HEIGHT // 2)
RIGHT_CORNER = (TILE_WIDTH // 2, 0)


class DiamondTest(unittest.TestCase):
    def test_is_the_64_by_32_diamond_with_2_to_1_edges(self) -> None:
        shape = diamond()
        half = TILE_HEIGHT // 2
        widths = [len([x for x, y in shape if y == row]) for row in range(-half, half)]
        growing = list(range(ROW_GROWTH // 2, TILE_WIDTH, ROW_GROWTH))
        self.assertEqual(widths, [*growing, *reversed(growing)])
        self.assertEqual(len(shape), TILE_WIDTH * TILE_HEIGHT // 2)
        self.assertIn(TOP_CORNER, shape)
        self.assertNotIn(RIGHT_CORNER, shape)


class SeamsTest(unittest.TestCase):
    def test_frames_that_are_the_diamond_are_clean(self) -> None:
        self.assertEqual(seams(TILES), Seams(gaps=0, spills=0))
        self.assertTrue(seams(TILES).clean())

    def test_a_frame_missing_one_pixel_fails(self) -> None:
        found = seams([*TILES, diamond() - {CENTER}])
        self.assertEqual(found, Seams(gaps=1, spills=0))
        self.assertFalse(found.clean())

    def test_a_frame_with_one_extra_pixel_fails(self) -> None:
        found = seams([*TILES, diamond() | {RIGHT_CORNER}])
        self.assertEqual(found, Seams(gaps=0, spills=1))
        self.assertFalse(found.clean())


class ItemTilesTest(unittest.TestCase):
    def setUp(self) -> None:
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.palette = read_palette(PALETTE)

    def test_reads_each_frame_s_opaque_pixels_around_the_anchor(self) -> None:
        manifest = write_item(self.root / "tiles", "tank", directions=1)
        tiles = item_tiles(read_item(manifest, self.palette), manifest.parent)
        cell = {(x - ANCHOR[0], y - ANCHOR[1]) for y in range(CELL[1]) for x in range(CELL[0])}
        self.assertEqual(tiles, [cell] * sum(frames for frames, _ in SHEETS.values()))

    def test_rejects_an_item_drawn_in_32_directions(self) -> None:
        manifest = write_item(self.root / "tank", "tank")
        with self.assertRaises(NotATileError):
            item_tiles(read_item(manifest, self.palette), manifest.parent)


if __name__ == "__main__":
    unittest.main()
