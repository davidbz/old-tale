"""Writes every item's models and manifest, then prints each sheet's tracer arguments."""

import argparse
import shutil
from collections.abc import Sequence
from pathlib import Path

from item import Item, write_item
from models import calibration, light_tank, terrain

ITEMS = (calibration.item, light_tank.item, terrain.item)
MODELS, SPRITES = "models", "sprites"


def plan(items: Sequence[Item], out: Path) -> list[list[str]]:
    runs: list[list[str]] = []
    for item in items:
        models, sprites = Path(MODELS, item.name), Path(SPRITES, item.name)
        sheets = write_item(item, out / models)
        (out / sprites).mkdir(parents=True)
        manifest = f"{item.name}.item"
        shutil.copyfile(out / models / manifest, out / sprites / manifest)
        runs += [
            [sprites.as_posix(), sheet, *(path.relative_to(out).as_posix() for path in frames)]
            for sheet, frames in sheets.items()
        ]
    return runs


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path, help="the folder that build.sh traces and builds in")
    args = parser.parse_args()
    for run in plan([item() for item in ITEMS], args.out):
        print(" ".join(run))


if __name__ == "__main__":
    main()
