"""Damage that turns a model into a variant: parts removed or bent, paint scorched, emitters."""

import hashlib
import itertools
from collections.abc import Callable, Collection, Iterator, Sequence
from dataclasses import replace
from enum import Enum

from model import Axis, Model, Paint, Part, Point, flatten, rotate

BEND_LEAST = 0.6
SCORCH_LEAST = 0.85
DRAW_BYTES = 8
BYTE_BITS = 8
DRAW_RANGE = 1 << (DRAW_BYTES * BYTE_BITS)


class Rule(Enum):
    NO_PART = "names no part of the model"
    NO_PAINT = "names no paint of the model"
    COUNT = "asks for a count outside 1 to its number of candidates"


class DamageError(ValueError):
    def __init__(self, rule: Rule, subject: str) -> None:
        super().__init__(f"{subject} {rule.value}")
        self.rule = rule


def draws(seed: int) -> Iterator[float]:
    for index in itertools.count():
        digest = hashlib.sha256(f"{seed}:{index}".encode()).digest()
        yield int.from_bytes(digest[:DRAW_BYTES]) / DRAW_RANGE


def between(draw: Iterator[float], low: float, high: float) -> float:
    return low + (high - low) * next(draw)


def part_names(model: Model) -> set[str]:
    return {part.name for part, _ in flatten(model.parts)}


def paint_names(model: Model) -> set[str]:
    parts = [part for part, _ in flatten(model.parts)]
    return {part.material.name for part in parts if isinstance(part.material, Paint)}


def check(names: Collection[str], known: set[str], rule: Rule) -> None:
    unknown = set(names) - known
    if unknown:
        raise DamageError(rule, ", ".join(sorted(unknown)))


def rebuild(parts: tuple[Part, ...], change: Callable[[Part], Part | None]) -> tuple[Part, ...]:
    changed = (change(part) for part in parts)
    return tuple(replace(part, children=rebuild(part.children, change)) for part in changed if part)


def edit(model: Model, change: Callable[[Part], Part | None]) -> Model:
    return replace(model, parts=rebuild(model.parts, change))


def choose(model: Model, candidates: Sequence[str], count: int, draw: Iterator[float]) -> set[str]:
    check(candidates, part_names(model), Rule.NO_PART)
    unique = sorted(set(candidates))
    if not 0 < count <= len(unique):
        raise DamageError(Rule.COUNT, f"{count} of {', '.join(unique)}")
    return set(sorted(unique, key=lambda _: next(draw))[:count])


def remove(model: Model, candidates: Sequence[str], count: int, seed: int) -> Model:
    gone = choose(model, candidates, count, draws(seed))
    return edit(model, lambda part: None if part.name in gone else part)


def bend(model: Model, candidates: Sequence[str], axis: Axis, degrees: float, seed: int) -> Model:
    draw = draws(seed)
    (name,) = choose(model, candidates, 1, draw)
    turn = rotate(axis, degrees * between(draw, BEND_LEAST, 1))
    return edit(
        model,
        lambda part: replace(part, transform=part.transform @ turn) if part.name == name else part,
    )


def scorch(model: Model, paints: Collection[str], amount: float, seed: int) -> Model:
    check(paints, paint_names(model), Rule.NO_PAINT)
    draw = draws(seed)
    burnt = {name: amount * between(draw, SCORCH_LEAST, 1) for name in sorted(paints)}

    def char(part: Part) -> Part:
        paint = part.material
        if not isinstance(paint, Paint) or paint.name not in burnt:
            return part
        weathering = replace(paint.weathering, scorch=burnt[paint.name])
        return replace(part, material=replace(paint, weathering=weathering))

    return edit(model, char)


def emit(model: Model, point: Point, spread: float, seed: int) -> Model:
    draw = draws(seed)
    x, y, z = point.at
    at = (x + between(draw, -spread, spread), y + between(draw, -spread, spread), z)
    return replace(model, points=(*model.points, replace(point, at=at)))
