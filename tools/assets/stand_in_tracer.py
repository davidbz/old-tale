#!/usr/bin/env python3
"""Stands in for old-tale-spritetracer in build_test.sh: writes one-color sheets of any model."""

import argparse
from pathlib import Path

from sprites import DIRECTIONS, read_palette
from tbl import named, parse, read_name
from test_palette import WEST_INDEX
from test_png import png
from test_sprites import CELL, SHADOW_INDEX, sheet_text


def point_kinds(model: Path) -> dict[str, str]:
    points = named(parse(model.read_bytes()), "point")
    return {name: section.value("kind", read_name) for name, section in points.items()}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("palette", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("name")
    parser.add_argument("models", type=Path, nargs="+")
    args = parser.parse_args()
    master = read_palette(args.palette).master()
    frames = len(args.models)
    size = (CELL[0] * DIRECTIONS, CELL[1] * frames)
    out, name = args.out, args.name
    (out / f"{name}.png").write_bytes(png(size, WEST_INDEX, master))
    (out / f"{name}.shadow.png").write_bytes(png(size, SHADOW_INDEX, master))
    sheet = sheet_text(frames, point_kinds(args.models[0]))
    (out / f"{name}.sheet").write_text(sheet, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
