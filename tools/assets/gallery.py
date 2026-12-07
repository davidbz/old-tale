"""Writes the asset gallery: an index, and a page per item that plays its sprite sheets."""

import argparse
import html
import json
import shutil
from dataclasses import asdict
from pathlib import Path
from string import Template

from sprites import Item, Problem, read_item, read_palette, require

STATIC_FILES = ("gallery.js", "gallery.css")
HERE = Path(__file__).parent
INDEX_TITLE = "Old Tale asset gallery"
PAGE = Template("""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>$title</title>
<link rel="stylesheet" href="gallery.css">
</head>
<body>
$body
</body>
</html>
""")


def render_item(item: Item) -> str:
    data = json.dumps(asdict(item), separators=(",", ":")).replace("<", "\\u003c")
    title = html.escape(item.name)
    body = f"""<p><a href="index.html">All items</a></p>
<h1>{title}</h1>
<main id="gallery"></main>
<script type="application/json" id="item">{data}</script>
<script src="gallery.js"></script>"""
    return PAGE.substitute(title=title, body=body)


def render_index(names: list[str]) -> str:
    links = "\n".join(
        f'<li><a href="{html.escape(n)}.html">{html.escape(n)}</a></li>' for n in names
    )
    return PAGE.substitute(title=INDEX_TITLE, body=f"<h1>{INDEX_TITLE}</h1>\n<ul>\n{links}\n</ul>")


def write_gallery(palette_path: Path, paths: list[Path], out: Path) -> list[str]:
    palette = read_palette(palette_path)
    items: dict[str, Item] = {}
    for path in paths:
        item = read_item(path, palette)
        require(item.name not in items, Problem.DUPLICATE, path)
        items[item.name] = item
    names = sorted(items)
    out.mkdir(parents=True, exist_ok=True)
    for name in names:
        (out / f"{name}.html").write_text(render_item(items[name]), encoding="utf-8")
    for name in STATIC_FILES:
        shutil.copyfile(HERE / name, out / name)
    (out / "index.html").write_text(render_index(names), encoding="utf-8")
    return names


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("palette", type=Path, help="data/palette.tbl")
    parser.add_argument("out", type=Path, help="the folder to write the gallery into")
    parser.add_argument("items", type=Path, nargs="+", help="ITEM.item files, next to their sheets")
    args = parser.parse_args()
    names = write_gallery(args.palette, args.items, args.out)
    print(f"{len(names)} items; wrote {args.out / 'index.html'}")


if __name__ == "__main__":
    main()
