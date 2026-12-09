"""Compares every frame of a one-direction item with the exact tile diamond, pixel for pixel."""

import argparse
import sys
from collections.abc import Sequence
from dataclasses import dataclass
from pathlib import Path

from models.terrain import HALF_TILE_HEIGHT_PX, HALF_TILE_WIDTH_PX
from sprites import (
    IDAT,
    IHDR,
    PNG_HEADER,
    Item,
    png_chunks,
    png_indices,
    read_item,
    read_palette,
)

type Pixel = tuple[int, int]

SAMPLES_PER_SIDE = 4
OPAQUE_SAMPLES = SAMPLES_PER_SIDE**2 // 2
SAMPLE_CENTER = 0.5
TRANSPARENT = 0


class NotATileError(ValueError):
    def __init__(self, sheet: str) -> None:
        super().__init__(f"{sheet} is drawn in more than one direction, so it isn't a tile")


@dataclass(frozen=True)
class Seams:
    gaps: int
    spills: int

    def clean(self) -> bool:
        return self == Seams(0, 0)


def inside(x: float, y: float) -> bool:
    return abs(x) / HALF_TILE_WIDTH_PX + abs(y) / HALF_TILE_HEIGHT_PX < 1


def sample_offsets() -> list[float]:
    return [(sample + SAMPLE_CENTER) / SAMPLES_PER_SIDE for sample in range(SAMPLES_PER_SIDE)]


def diamond() -> frozenset[Pixel]:
    offsets = sample_offsets()
    return frozenset(
        (x, y)
        for y in range(-HALF_TILE_HEIGHT_PX, HALF_TILE_HEIGHT_PX)
        for x in range(-HALF_TILE_WIDTH_PX, HALF_TILE_WIDTH_PX)
        if sum(inside(x + dx, y + dy) for dy in offsets for dx in offsets) >= OPAQUE_SAMPLES
    )


def seams(tiles: Sequence[frozenset[Pixel]]) -> Seams:
    shape = diamond()
    return Seams(
        gaps=sum(len(shape - tile) for tile in tiles),
        spills=sum(len(tile - shape) for tile in tiles),
    )


def frame_pixels(png: Path, cell: list[int], anchor: list[int], frame: int) -> frozenset[Pixel]:
    chunks = png_chunks(png.read_bytes(), png)
    width, height = PNG_HEADER.unpack(chunks[IHDR][0])[:2]
    indices = png_indices(b"".join(chunks[IDAT]), width, height, png)
    cell_width, cell_height = cell
    top = frame * cell_height
    return frozenset(
        (column - anchor[0], row - anchor[1])
        for row in range(cell_height)
        for column in range(cell_width)
        if indices[(top + row) * width + column] != TRANSPARENT
    )


def item_tiles(item: Item, folder: Path) -> list[frozenset[Pixel]]:
    for name, sheet in item.sheets.items():
        if sheet.directions != 1:
            raise NotATileError(name)
    return [
        frame_pixels(folder / f"{name}.png", sheet.cell, sheet.anchor, frame)
        for name, sheet in item.sheets.items()
        for frame in range(sheet.frames)
    ]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("palette", type=Path, help="data/palette.tbl")
    parser.add_argument("item", type=Path, help="the ITEM.item of a one-direction item")
    args = parser.parse_args()
    item = read_item(args.item, read_palette(args.palette))
    tiles = item_tiles(item, args.item.parent)
    found = seams(tiles)
    print(
        f"{item.name}: {len(tiles)} tiles, {found.gaps} pixels of the diamond missing,"
        f" {found.spills} pixels past it"
    )
    if not found.clean():
        sys.exit(1)


if __name__ == "__main__":
    main()
