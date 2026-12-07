"""Reads the master palette that the gallery draws and checks sprite sheets with."""

from collections.abc import Mapping
from dataclasses import dataclass
from enum import Enum
from pathlib import Path

from tbl import (
    Kind,
    Section,
    TblError,
    check_schema,
    named,
    only,
    parse,
    read_color,
    read_integer,
    read_name,
)

FORMAT_VERSION = 1
SHADES = 8
TRANSPARENT = "000000"

PALETTE_KINDS = {
    "palette": Kind(named=False, required=frozenset({"version"})),
    "ramp": Kind(named=True, optional=frozenset({"shades", "faction"})),
    "faction": Kind(named=True, required=frozenset({"shades"})),
}


class Problem(Enum):
    VERSION = f"has a version other than {FORMAT_VERSION}"
    RAMP = "needs either shades or a faction"
    FACTION = "needs exactly one ramp with a faction key"
    COLOR = "repeats a color or uses the transparent one"
    UNKNOWN = "names something its file doesn't define"


class SpriteError(ValueError):
    def __init__(self, problem: Problem, subject: object) -> None:
        super().__init__(f"{subject} {problem.value}")
        self.problem = problem


def lookup[T](things: Mapping[str, T], name: str, subject: str) -> T:
    if name not in things:
        raise SpriteError(Problem.UNKNOWN, f"{subject}: {name}")
    return things[name]


def require(ok: bool, problem: Problem, subject: object) -> None:
    if not ok:
        raise SpriteError(problem, subject)


def read_table(path: Path, kinds: Mapping[str, Kind], kind: str) -> list[Section]:
    try:
        sections = parse(path.read_bytes())
        check_schema(sections, kinds)
        version = only(sections, kind).value("version", read_integer)
    except TblError as error:
        error.add_note(str(path))
        raise
    require(version == FORMAT_VERSION, Problem.VERSION, path)
    return sections


def hex_colors(section: Section) -> list[str]:
    return [f"{color:06x}" for color in section.values("shades", read_color, SHADES)]


@dataclass(frozen=True)
class Palette:
    ramps: dict[str, list[str]]
    factions: dict[str, list[str]]
    faction: str

    def master(self) -> list[str]:
        return [TRANSPARENT, *(color for shades in self.ramps.values() for color in shades)]


def read_palette(path: Path) -> Palette:
    sections = read_table(path, PALETTE_KINDS, "palette")
    listed = [TRANSPARENT, *(c for s in sections if "shades" in s.fields for c in hex_colors(s))]
    require(len(set(listed)) == len(listed), Problem.COLOR, path)
    factions = {name: hex_colors(section) for name, section in named(sections, "faction").items()}
    ramps = named(sections, "ramp")
    for name, section in ramps.items():
        require(len(section.fields) == 1, Problem.RAMP, f"{path}: ramp {name}")
    painted = [name for name, section in ramps.items() if "faction" in section.fields]
    require(len(painted) == 1, Problem.FACTION, path)
    faction = ramps[painted[0]].value("faction", read_name)
    shades = lookup(factions, faction, f"{path}: ramp {painted[0]}")
    colors = {
        name: shades if name in painted else hex_colors(section) for name, section in ramps.items()
    }
    return Palette(colors, factions, faction)
