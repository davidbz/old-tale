import base64
import json
import re
import tempfile
import unittest
from pathlib import Path

from gallery import write_gallery
from sprites import Problem, SpriteError
from test_palette import PALETTE
from test_sprites import FIFTH, SHEETS, edit, write_item

DATA = re.compile(r'<script type="application/json" id="item">(.*?)</script>', re.DOTALL)


class GalleryTest(unittest.TestCase):
    def setUp(self) -> None:
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.tank = write_item(self.root / "a", "tank")
        self.out = self.root / "gallery"

    def page(self, name: str) -> str:
        return (self.out / f"{name}.html").read_text(encoding="utf-8")

    def test_index_links_every_item_by_name(self) -> None:
        jeep = write_item(self.root / "b", "jeep")
        self.assertEqual(write_gallery(PALETTE, [self.tank, jeep], self.out), ["jeep", "tank"])
        index = (self.out / "index.html").read_text(encoding="utf-8")
        jeep_link, tank_link = '<a href="jeep.html">jeep</a>', '<a href="tank.html">tank</a>'
        self.assertLess(index.index(jeep_link), index.index(tank_link))

    def test_each_page_uses_the_shared_script_and_style(self) -> None:
        write_gallery(PALETTE, [self.tank], self.out)
        for name in ("gallery.js", "gallery.css"):
            self.assertIn(f'"{name}"', self.page("tank"))
            self.assertTrue((self.out / name).is_file(), name)
        self.assertNotIn("http", self.page("tank"))

    def test_page_embeds_the_metadata_and_every_png(self) -> None:
        write_gallery(PALETTE, [self.tank], self.out)
        match = DATA.search(self.page("tank"))
        self.assertIsNotNone(match)
        data = json.loads(match[1] if match else "")
        self.assertEqual(data["name"], "tank")
        self.assertEqual([variant["name"] for variant in data["variants"]], ["pristine", "wreck"])
        exhaust = data["sheets"]["tank.pristine.hull.move"]["points"]["exhaust"]
        self.assertEqual(exhaust["offsets"][FIFTH], [FIFTH, -FIFTH])
        self.assertEqual(data["palette"]["faction"], "west")
        for sheet in SHEETS:
            for suffix in (".png", ".shadow.png"):
                png = (self.tank.parent / f"tank.{sheet}{suffix}").read_bytes()
                self.assertIn(base64.b64encode(png).decode("ascii"), match[1] if match else "")

    def test_fails_on_a_second_item_of_one_name(self) -> None:
        with self.assertRaises(SpriteError) as caught:
            write_gallery(PALETTE, [self.tank, self.tank], self.out)
        self.assertEqual(caught.exception.problem, Problem.DUPLICATE)
        self.assertFalse(self.out.exists())

    def test_writes_nothing_when_a_later_item_is_bad(self) -> None:
        jeep = write_item(self.root / "b", "jeep")
        edit(jeep, "version = 1", "version = 2")
        with self.assertRaises(SpriteError) as caught:
            write_gallery(PALETTE, [self.tank, jeep], self.out)
        self.assertEqual(caught.exception.problem, Problem.VERSION)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
