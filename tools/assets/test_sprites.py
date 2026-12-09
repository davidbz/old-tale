import base64
import tempfile
import unittest
from pathlib import Path

from sprites import (
    DIRECTIONS,
    Animation,
    Layer,
    Problem,
    SpriteError,
    read_item,
    read_palette,
    read_sheet,
)
from tbl import MAX_ITEMS, Fault, TblError
from test_palette import PALETTE, WEST_INDEX
from test_png import png

CELL = (4, 3)
ANCHOR = (2, 2)
SHADOW_INDEX = 1
FIFTH = 5
GOLDEN = Path(__file__).resolve().parents[2] / "tests" / "golden" / "tracer"
GOLDEN_FRAMES = 2
TOO_MANY_FRAMES = " ".join(["80"] * (MAX_ITEMS + 1))

MANIFEST = """\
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
turret = idle

[variant wreck]
wreck = idle

[animation idle]
frame_ms = 1000
loop = 1

[animation move]
frame_ms = 80 120
loop = 0
"""
SHEETS = {
    "pristine.hull.idle": (1, {"turret_mount": "mount"}),
    "pristine.hull.move": (2, {"turret_mount": "mount", "exhaust": "smoke"}),
    "pristine.turret.idle": (1, {"muzzle": "muzzle"}),
    "wreck.wreck.idle": (1, {"fire": "fire"}),
}


def sheet_text(frames: int, points: dict[str, str], directions: int = DIRECTIONS) -> str:
    lines = ["[sheet]", "version = 1", f"directions = {directions}", f"frames = {frames}"]
    lines += [f"cell = {CELL[0]} {CELL[1]}", f"anchor = {ANCHOR[0]} {ANCHOR[1]}"]
    for name, kind in points.items():
        lines += ["", f"[point {name}]", f"kind = {kind}"]
        lines += [f"d{d:02d} = {d} {-d}" for d in range(directions)]
    return "\n".join(lines) + "\n"


type SheetSpec = tuple[int, dict[str, str]]


def write_sheet(folder: Path, stem: str, spec: SheetSpec, directions: int) -> None:
    frames, points = spec
    master = read_palette(PALETTE).master()
    size = (CELL[0] * directions, CELL[1] * frames)
    text = sheet_text(frames, points, directions)
    (folder / f"{stem}.sheet").write_text(text, encoding="utf-8")
    (folder / f"{stem}.png").write_bytes(png(size, WEST_INDEX, master))
    (folder / f"{stem}.shadow.png").write_bytes(png(size, SHADOW_INDEX, master))


def write_item(folder: Path, name: str, directions: int = DIRECTIONS) -> Path:
    folder.mkdir(parents=True)
    for sheet, frames_and_points in SHEETS.items():
        write_sheet(folder, f"{name}.{sheet}", frames_and_points, directions)
    manifest = folder / f"{name}.item"
    manifest.write_text(MANIFEST, encoding="utf-8")
    return manifest


def edit(path: Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    at = text.index(old)
    path.write_text(text[:at] + new + text[at + len(old) :], encoding="utf-8")


ITEM_EDITS = [
    (Problem.VERSION, "tank.item", "version = 1", "version = 2"),
    (Problem.VARIANTS, "tank.item", "variants = pristine wreck", "variants = pristine"),
    (Problem.REPEAT, "tank.item", "variants = pristine wreck", "variants = pristine wreck wreck"),
    (Problem.REPEAT, "tank.item", "hull = idle move", "hull = idle idle move"),
    (Problem.EMPTY_VARIANT, "tank.item", "[variant wreck]\nwreck = idle", "[variant wreck]"),
    (Problem.NONE_LAYER, "tank.item", "[layer wreck]", "[layer none]\nparent = none\n[layer x]"),
    (Problem.LOOP, "tank.item", "parent = none", "parent = hull\nmount = turret_mount"),
    (Problem.LOOP, "tank.item", "parent = none", "parent = turret\nmount = turret_mount"),
    (Problem.UNKNOWN, "tank.item", "hull = idle move", "hulk = idle move"),
    (Problem.UNKNOWN, "tank.item", "turret = idle", "turret = aim"),
    (Problem.UNKNOWN, "tank.item", "parent = hull", "parent = hulk"),
    (Problem.MOUNT, "tank.item", "mount = turret_mount\n", ""),
    (Problem.PARENT, "tank.item", "wreck = idle", "wreck = idle\nturret = idle"),
    (Problem.NUMBER, "tank.item", "loop = 1", "loop = 2"),
    (Problem.NUMBER, "tank.item", "frame_ms = 80 120", "frame_ms = 80 0"),
    (Problem.DIRECTIONS, "tank.wreck.wreck.idle.sheet", "directions = 32", "directions = 16"),
    (Problem.FRAMES, "tank.pristine.hull.move.sheet", "frames = 2", "frames = 3"),
    (Problem.NUMBER, "tank.pristine.hull.idle.sheet", "cell = 4 3", "cell = 0 3"),
    (Problem.POINT_KIND, "tank.wreck.wreck.idle.sheet", "kind = fire", "kind = flame"),
    (Problem.NO_MOUNT, "tank.pristine.hull.move.sheet", "[point turret_mount]", "[point mount]"),
    (Problem.NO_MOUNT, "tank.pristine.hull.idle.sheet", "kind = mount", "kind = smoke"),
]
TABLE_EDITS = [
    (Fault.UNKNOWN_KEY, "tank.pristine.hull.idle.sheet", "frames = 1", "frames = 1\nscale = 2"),
    (Fault.MISSING_KEY, "tank.pristine.turret.idle.sheet", "d31 = 31 -31\n", ""),
    (Fault.UNKNOWN_SECTION, "tank.item", "[layer wreck]", "[level wreck]"),
    (Fault.VALUE, "tank.pristine.turret.idle.sheet", "anchor = 2 2", "anchor = 2"),
    (Fault.VALUE, "tank.item", "frame_ms = 80 120", f"frame_ms = {TOO_MANY_FRAMES}"),
]


class SpriteTest(unittest.TestCase):
    def setUp(self) -> None:
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.palette = read_palette(PALETTE)
        self.tank = write_item(self.root / "tank", "tank")

    def edited(self, name: str, old: str, new: str) -> Path:
        folder = self.root / f"edit{len(list(self.root.iterdir()))}"
        manifest = write_item(folder, "tank")
        edit(folder / name, old, new)
        return manifest

    def test_reads_the_manifest_and_sheets(self) -> None:
        item = read_item(self.tank, self.palette)
        self.assertEqual(item.name, "tank")
        self.assertEqual([v.name for v in item.variants], ["pristine", "wreck"])
        self.assertEqual(item.variants[0].layers, {"hull": ["idle", "move"], "turret": ["idle"]})
        self.assertEqual(item.layers[1], Layer("turret", "hull", "turret_mount"))
        self.assertEqual(item.animations["move"], Animation([80, 120], loop=False))
        move = item.sheets["tank.pristine.hull.move"]
        self.assertEqual((move.frames, move.cell, move.anchor), (2, list(CELL), list(ANCHOR)))
        self.assertEqual(move.points["exhaust"].kind, "smoke")
        self.assertEqual(move.points["exhaust"].offsets[FIFTH], [FIFTH, -FIFTH])

    def test_reads_an_item_drawn_in_one_direction(self) -> None:
        item = read_item(write_item(self.root / "one", "tank", directions=1), self.palette)
        self.assertEqual({sheet.directions for sheet in item.sheets.values()}, {1})
        exhaust = item.sheets["tank.pristine.hull.move"].points["exhaust"]
        self.assertEqual(exhaust.offsets, [[0, 0]])

    def test_fails_on_an_item_whose_sheets_differ_in_directions(self) -> None:
        write_sheet(self.tank.parent, "tank.wreck.wreck.idle", SHEETS["wreck.wreck.idle"], 1)
        with self.assertRaises(SpriteError) as caught:
            read_item(self.tank, self.palette)
        self.assertEqual(caught.exception.problem, Problem.MIXED_DIRECTIONS)

    def test_fails_on_a_point_offset_past_the_sheet_s_directions(self) -> None:
        manifest = write_item(self.root / "one", "tank", directions=1)
        edit(manifest.parent / "tank.wreck.wreck.idle.sheet", "d00 = 0 0", "d00 = 0 0\nd01 = 1 -1")
        with self.assertRaises(TblError) as caught:
            read_item(manifest, self.palette)
        self.assertEqual(caught.exception.fault, Fault.UNKNOWN_KEY)

    def test_embeds_each_png_as_a_data_uri(self) -> None:
        item = read_item(self.tank, self.palette)
        for name, sheet in item.sheets.items():
            for uri, suffix in ((sheet.png, ".png"), (sheet.shadow, ".shadow.png")):
                data = (self.tank.parent / f"{name}{suffix}").read_bytes()
                self.assertEqual(uri, "data:image/png;base64," + base64.b64encode(data).decode())

    def test_fails_on_each_bad_manifest_and_sheet(self) -> None:
        for problem, name, old, new in ITEM_EDITS:
            with self.subTest(problem=problem.name, new=new):
                manifest = self.edited(name, old, new)
                with self.assertRaises(SpriteError) as caught:
                    read_item(manifest, self.palette)
                self.assertEqual(caught.exception.problem, problem)

    def test_fails_on_each_table_error(self) -> None:
        for fault, name, old, new in TABLE_EDITS:
            with self.subTest(fault=fault.name):
                manifest = self.edited(name, old, new)
                with self.assertRaises(TblError) as caught:
                    read_item(manifest, self.palette)
                self.assertEqual(caught.exception.fault, fault)

    def test_fails_on_an_item_file_name_that_isn_t_a_name(self) -> None:
        for name in ("Tank", "tank.v2"):
            with self.subTest(name=name):
                manifest = write_item(self.root / name, name)
                with self.assertRaises(SpriteError) as caught:
                    read_item(manifest, self.palette)
                self.assertEqual(caught.exception.problem, Problem.ITEM_NAME)

    def test_checks_each_png_at_its_sheet_s_size_and_indices(self) -> None:
        size = (CELL[0] * DIRECTIONS, CELL[1])
        wrong = [
            (Problem.PNG_FORMAT, ".png", png((size[0], size[1] + 1), WEST_INDEX)),
            (Problem.PNG_INDEX, ".shadow.png", png(size, WEST_INDEX)),
        ]
        for problem, suffix, data in wrong:
            with self.subTest(problem=problem.name):
                manifest = write_item(self.root / problem.name, "tank")
                (manifest.parent / f"tank.wreck.wreck.idle{suffix}").write_bytes(data)
                with self.assertRaises(SpriteError) as caught:
                    read_item(manifest, self.palette)
                self.assertEqual(caught.exception.problem, problem)

    def test_reads_the_tracer_s_golden_sheet(self) -> None:
        sheet = read_sheet(GOLDEN, "sheet", GOLDEN_FRAMES, self.palette)
        kinds = {name: point.kind for name, point in sheet.points.items()}
        self.assertEqual(kinds, {"muzzle": "muzzle", "smoke": "smoke"})

    def test_fails_on_a_missing_sheet_file(self) -> None:
        (self.tank.parent / "tank.pristine.turret.idle.png").unlink()
        with self.assertRaises(FileNotFoundError):
            read_item(self.tank, self.palette)


if __name__ == "__main__":
    unittest.main()
