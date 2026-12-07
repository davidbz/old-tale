"""Writes a page that shows each golden image a PR adds, changes, or removes."""

import argparse
import base64
import html
from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from string import Template

ZOOM = 4
IMAGE_SUFFIX = ".png"
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
PAGE = Template((Path(__file__).parent / "golden_diff.html").read_text(encoding="utf-8"))


class Kind(Enum):
    ADDED = "added"
    CHANGED = "changed"
    REMOVED = "removed"


@dataclass(frozen=True)
class Change:
    path: str
    kind: Kind
    old: bytes | None
    new: bytes | None


def read_tree(root: Path) -> dict[str, bytes]:
    if not root.is_dir():
        raise NotADirectoryError(root)
    return {
        path.relative_to(root).as_posix(): path.read_bytes()
        for path in sorted(root.rglob("*"))
        if path.is_file()
    }


def compare(base: dict[str, bytes], head: dict[str, bytes]) -> list[Change]:
    changes = []
    for path in sorted(base.keys() | head.keys()):
        old = base.get(path)
        new = head.get(path)
        if old == new:
            continue
        if old is None:
            changes.append(Change(path, Kind.ADDED, None, new))
            continue
        if new is None:
            changes.append(Change(path, Kind.REMOVED, old, None))
            continue
        changes.append(Change(path, Kind.CHANGED, old, new))
    return changes


class NotAPngError(ValueError):
    def __init__(self, path: str, role: str) -> None:
        super().__init__(f"{path} ({role}) is not a PNG file")


def is_image(path: str) -> bool:
    return path.lower().endswith(IMAGE_SUFFIX)


def image_tag(path: str, data: bytes | None, role: str) -> str:
    if data is None:
        return f'<div class="none">no {role} image</div>'
    if not data.startswith(PNG_SIGNATURE):
        raise NotAPngError(path, role)
    uri = "data:image/png;base64," + base64.b64encode(data).decode("ascii")
    image = f'<img class="{role}" src="{uri}" alt="{role}">'
    return f"<figure>{image}<figcaption>{role}</figcaption></figure>"


def render_change(change: Change) -> str:
    title = f"<h2>{html.escape(change.path)} <span>{change.kind.value}</span></h2>"
    if not is_image(change.path):
        return f'<section class="file">{title}<p>Not an image. See the PR diff.</p></section>'
    images = image_tag(change.path, change.old, "old") + image_tag(change.path, change.new, "new")
    diff = '<figure><canvas class="diff"></canvas><figcaption>changed pixels</figcaption></figure>'
    return f'<section class="image">{title}<div class="row">{images}{diff}</div></section>'


def render_page(changes: list[Change]) -> str:
    summary = (
        f"<p>{len(changes)} files changed under tests/golden/.</p>"
        if changes
        else "<p>No golden images changed.</p>"
    )
    sections = "\n".join(render_change(change) for change in changes)
    return PAGE.substitute(summary=summary, sections=sections, zoom=ZOOM)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path, help="tests/golden/ as of the base")
    parser.add_argument("head", type=Path, help="tests/golden/ as of the head")
    parser.add_argument("out", type=Path, help="the page to write")
    args = parser.parse_args()
    changes = compare(read_tree(args.base), read_tree(args.head))
    args.out.write_text(render_page(changes), encoding="utf-8")
    print(f"{len(changes)} golden files changed; wrote {args.out}")


if __name__ == "__main__":
    main()
