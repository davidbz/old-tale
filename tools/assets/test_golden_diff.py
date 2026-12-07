import base64
import tempfile
import unittest
from pathlib import Path

from golden_diff import PNG_SIGNATURE, Kind, NotAPngError, compare, read_tree, render_page

PNG_A = PNG_SIGNATURE + b"a"
PNG_B = PNG_SIGNATURE + b"b"


def payload(data: bytes) -> str:
    return base64.b64encode(data).decode("ascii")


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
        self.assertIn(payload(PNG_A), page)
        self.assertIn(payload(PNG_B), page)

    def test_shows_only_the_new_image_of_an_added_file(self) -> None:
        page = render_page(compare({}, {"a.png": PNG_B}))
        self.assertIn(payload(PNG_B), page)
        self.assertIn("no old image", page)

    def test_shows_only_the_old_image_of_a_removed_file(self) -> None:
        page = render_page(compare({"a.png": PNG_A}, {}))
        self.assertIn(payload(PNG_A), page)
        self.assertIn("no new image", page)

    def test_treats_an_uppercase_suffix_as_an_image(self) -> None:
        self.assertIn(payload(PNG_B), render_page(compare({}, {"A.PNG": PNG_B})))

    def test_fails_on_a_png_path_that_is_not_a_png(self) -> None:
        with self.assertRaises(NotAPngError):
            render_page(compare({}, {"bad.png": b"not a png"}))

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
