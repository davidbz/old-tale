import tempfile
import unittest
from pathlib import Path

from golden_diff import Kind, compare, read_tree, render_page

PNG_A = b"\x89PNG a"
PNG_B = b"\x89PNG b"


class CompareTest(unittest.TestCase):
    def test_reports_added_changed_and_removed(self) -> None:
        base = {"a.png": PNG_A, "b.png": PNG_A, "same.png": PNG_A}
        head = {"b.png": PNG_B, "c.png": PNG_B, "same.png": PNG_A}
        changes = compare(base, head)
        self.assertEqual(
            [(c.path, c.kind) for c in changes],
            [("a.png", Kind.REMOVED), ("b.png", Kind.CHANGED), ("c.png", Kind.ADDED)],
        )

    def test_no_changes_when_trees_match(self) -> None:
        self.assertEqual(compare({"a.png": PNG_A}, {"a.png": PNG_A}), [])


class PageTest(unittest.TestCase):
    def test_says_so_when_nothing_changed(self) -> None:
        self.assertIn("No golden images changed.", render_page([]))

    def test_shows_old_and_new_images_of_a_change(self) -> None:
        page = render_page(compare({"x/a.png": PNG_A}, {"x/a.png": PNG_B}))
        self.assertIn("x/a.png", page)
        self.assertIn('class="old"', page)
        self.assertIn('class="new"', page)

    def test_lists_a_non_image_without_images(self) -> None:
        page = render_page(compare({}, {"cube.model": b"[model]"}))
        self.assertIn("cube.model", page)
        self.assertIn("Not an image", page)
        self.assertNotIn("data:image/png", page)

    def test_escapes_paths(self) -> None:
        page = render_page(compare({}, {"<b>.png": PNG_A}))
        self.assertIn("&lt;b&gt;.png", page)


class ReadTreeTest(unittest.TestCase):
    def test_reads_nested_files_by_relative_path(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "sub").mkdir()
            (root / "sub" / "a.png").write_bytes(PNG_A)
            self.assertEqual(read_tree(root), {"sub/a.png": PNG_A})

    def test_fails_on_a_missing_folder(self) -> None:
        with tempfile.TemporaryDirectory() as tmp, self.assertRaises(NotADirectoryError):
            read_tree(Path(tmp) / "missing")


if __name__ == "__main__":
    unittest.main()
