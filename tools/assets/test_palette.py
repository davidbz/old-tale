import tempfile
import unittest
from pathlib import Path

from sprites import MAX_FACTIONS, MAX_RAMPS, SHADES, TRANSPARENT, Problem, SpriteError, read_palette
from tbl import Fault, TblError

PALETTE = Path(__file__).resolve().parents[2] / "data" / "palette.tbl"
RAMPS = ["grey", "mud", "olive", "rust", "faction", "fire", "snow"]
FACTIONS = ["west", "east", "west_alt", "east_alt"]
DARKEST_GREY = "161718"
WEST_INDEX = 33
NEW_SHADES = " ".join(f"0000{shade:02x}" for shade in range(1, SHADES + 1))


def extra(kind: str, number: int) -> str:
    shades = " ".join(f"01{number:02x}{shade:02x}" for shade in range(SHADES))
    return f"[{kind} extra{number}]\nshades = {shades}\n"


EXTRA_RAMPS = "".join(extra("ramp", number) for number in range(MAX_RAMPS + 1 - len(RAMPS)))
EXTRA_FACTIONS = "".join(extra("faction", n) for n in range(MAX_FACTIONS + 1 - len(FACTIONS)))

PALETTE_EDITS = [
    (Problem.VERSION, "version = 1", "version = 2"),
    (Problem.COLOR, "shades = 161718", "shades = 171412"),
    (Problem.COLOR, "shades = 161718", "shades = 000000"),
    (Problem.RAMP, "faction = west", f"faction = west\nshades = {NEW_SHADES}"),
    (Problem.RAMP, "[ramp snow]\n", "[ramp snow]\n[ramp slush]\n"),
    (Problem.FACTION, "[ramp faction]\nfaction = west\n", ""),
    (Problem.FACTION, "[ramp snow]\n", "[ramp ally]\nfaction = east\n[ramp snow]\n"),
    (Problem.UNKNOWN, "faction = west", "faction = north"),
    (Problem.SIZE, "[ramp snow]\n", EXTRA_RAMPS + "[ramp snow]\n"),
    (Problem.SIZE, "[faction west]\n", EXTRA_FACTIONS + "[faction west]\n"),
]


class PaletteTest(unittest.TestCase):
    def edited(self, old: str, new: str) -> Path:
        path = Path(self.enterContext(tempfile.TemporaryDirectory())) / "palette.tbl"
        text = PALETTE.read_text(encoding="utf-8")
        self.assertIn(old, text)
        path.write_text(text.replace(old, new, 1), encoding="utf-8")
        return path

    def test_reads_the_ramps_in_file_order_with_the_faction_s_shades(self) -> None:
        palette = read_palette(PALETTE)
        self.assertEqual(list(palette.ramps), RAMPS)
        self.assertEqual(list(palette.factions), FACTIONS)
        self.assertEqual(palette.faction, "west")
        self.assertEqual(palette.ramps["faction"], palette.factions["west"])

    def test_master_is_transparent_then_every_ramp_s_shades(self) -> None:
        master = read_palette(PALETTE).master()
        self.assertEqual(len(master), 1 + SHADES * len(RAMPS))
        self.assertEqual(master[:2], [TRANSPARENT, DARKEST_GREY])
        west = read_palette(PALETTE).factions["west"]
        self.assertEqual(master[WEST_INDEX : WEST_INDEX + SHADES], west)

    def test_fails_on_each_bad_palette(self) -> None:
        for problem, old, new in PALETTE_EDITS:
            with self.subTest(problem=problem.name, new=new):
                with self.assertRaises(SpriteError) as caught:
                    read_palette(self.edited(old, new))
                self.assertEqual(caught.exception.problem, problem)

    def test_fails_on_shades_that_aren_t_8_colors(self) -> None:
        with self.assertRaises(TblError) as caught:
            read_palette(self.edited("shades = 161718 2d3033", "shades = 161718"))
        self.assertEqual(caught.exception.fault, Fault.VALUE)


if __name__ == "__main__":
    unittest.main()
