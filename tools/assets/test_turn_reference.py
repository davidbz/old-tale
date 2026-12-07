import re
import unittest
from pathlib import Path

from turn_reference import table_lines

CAMERA_TEST = Path(__file__).resolve().parents[2] / "tests" / "unit" / "test_tracer_camera.c"
TURN_TABLE = re.compile(r"k_turns\[TRACER_DIRECTIONS\] = \{\n(.*?)\n\};", re.DOTALL)


class TurnReferenceTest(unittest.TestCase):
    def test_the_c_test_embeds_the_generated_table(self) -> None:
        found = TURN_TABLE.search(CAMERA_TEST.read_text(encoding="utf-8"))
        if found is None:
            self.fail("test_tracer_camera.c has no k_turns table")
        self.assertEqual(found.group(1).split("\n"), table_lines())


if __name__ == "__main__":
    unittest.main()
