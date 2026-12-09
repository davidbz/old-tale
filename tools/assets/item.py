"""An item's layers, animations, and variants, written as the ITEM.item manifest and its models."""

from __future__ import annotations

from collections import Counter
from dataclasses import dataclass
from decimal import Decimal
from enum import Enum
from pathlib import Path

from model import (
    DEFAULT_LOOK,
    FORMAT_VERSION,
    Fields,
    Look,
    Model,
    PointKind,
    check_name,
    check_unique,
    rounded,
    section,
    triple,
    unique_by_name,
    write_model,
)

NO_PARENT = "none"
MAX_LIST = 32
FRAME_DIGITS = 2


class Rule(Enum):
    NONE_LAYER = "can't be a layer's name, since it means no parent"
    MOUNT = "has a mount without a parent, or a parent without a mount"
    FRAME_MS = "needs one or more frame durations above 0"
    LIST = f"would write a list of more than {MAX_LIST} values"
    FRAME_COUNT = "has a frame count that differs from its animation's frame_ms"
    NO_SHEETS = "draws no layer"
    NO_VARIANTS = "has no variants"
    ROOT_GROUND = "is a layer with no parent, so its ground must be 0"
    NO_PARENT = "draws a layer without its parent"
    NO_MOUNT = "has a parent frame without the mount point"
    MOUNT_MOVES = "has a mount point that moves across its parent's frames"
    GROUND = "has a ground that isn't minus the z of its mount"


class ItemError(ValueError):
    def __init__(self, rule: Rule, subject: str) -> None:
        super().__init__(f"{subject} {rule.value}")
        self.rule = rule


def check_list(count: int, what: str) -> None:
    if count > MAX_LIST:
        raise ItemError(Rule.LIST, what)


@dataclass(frozen=True)
class Layer:
    name: str
    parent: Layer | None = None
    mount: str | None = None

    def __post_init__(self) -> None:
        check_name(self.name, "layer")
        if self.name == NO_PARENT:
            raise ItemError(Rule.NONE_LAYER, f"layer {self.name}")
        if (self.parent is None) != (self.mount is None):
            raise ItemError(Rule.MOUNT, f"layer {self.name}")
        if self.mount is not None:
            check_name(self.mount, "mount")


@dataclass(frozen=True)
class Animation:
    name: str
    frame_ms: tuple[int, ...]
    loop: bool

    def __post_init__(self) -> None:
        check_name(self.name, "animation")
        if not self.frame_ms or min(self.frame_ms) <= 0:
            raise ItemError(Rule.FRAME_MS, f"animation {self.name}")
        check_list(len(self.frame_ms), f"animation {self.name}")


@dataclass(frozen=True)
class Sheet:
    layer: Layer
    animation: Animation
    frames: tuple[Model, ...]

    def __post_init__(self) -> None:
        if len(self.frames) != len(self.animation.frame_ms):
            raise ItemError(Rule.FRAME_COUNT, f"sheet {self.layer.name}.{self.animation.name}")


@dataclass(frozen=True)
class Variant:
    name: str
    sheets: tuple[Sheet, ...]

    def __post_init__(self) -> None:
        check_name(self.name, "variant")
        if not self.sheets:
            raise ItemError(Rule.NO_SHEETS, f"variant {self.name}")
        check_unique((f"{s.layer.name}.{s.animation.name}" for s in self.sheets), "sheet")
        for layer, count in Counter(sheet.layer.name for sheet in self.sheets).items():
            check_list(count, f"variant {self.name}, layer {layer}")
        for sheet in self.sheets:
            self.check_ground(sheet)

    def check_ground(self, sheet: Sheet) -> None:
        where = f"variant {self.name}, layer {sheet.layer.name},"
        parent, mount = sheet.layer.parent, sheet.layer.mount
        rule, ground = Rule.ROOT_GROUND, Decimal(0)
        if parent is not None and mount is not None:
            _, _, mount_z = self.mount_at(parent, mount, where)
            rule, ground = Rule.GROUND, -mount_z
        if any(rounded(frame.ground) != ground for frame in sheet.frames):
            raise ItemError(rule, where)

    def mount_at(self, parent: Layer, mount: str, where: str) -> tuple[Decimal, Decimal, Decimal]:
        frames = [frame for s in self.sheets if s.layer == parent for frame in s.frames]
        if not frames:
            raise ItemError(Rule.NO_PARENT, where)
        spots: set[tuple[Decimal, Decimal, Decimal]] = set()
        for frame in frames:
            point = frame.point(mount)
            if point is None or point.kind != PointKind.MOUNT:
                raise ItemError(Rule.NO_MOUNT, where)
            spots.add(triple([rounded(value) for value in point.at]))
        if len(spots) != 1:
            raise ItemError(Rule.MOUNT_MOVES, where)
        return spots.pop()


@dataclass(frozen=True)
class Item:
    name: str
    variants: tuple[Variant, ...]
    look: Look = DEFAULT_LOOK

    def __post_init__(self) -> None:
        check_name(self.name, "item")
        if not self.variants:
            raise ItemError(Rule.NO_VARIANTS, f"item {self.name}")
        check_list(len(self.variants), f"item {self.name}")
        check_unique((variant.name for variant in self.variants), "variant")
        self.layers()
        self.animations()

    def sheets(self) -> list[Sheet]:
        return [sheet for variant in self.variants for sheet in variant.sheets]

    def layers(self) -> list[Layer]:
        return unique_by_name((a for s in self.sheets() for a in lineage(s.layer)), "layer")

    def animations(self) -> list[Animation]:
        return unique_by_name((sheet.animation for sheet in self.sheets()), "animation")

    def sheet_name(self, variant: Variant, sheet: Sheet) -> str:
        return f"{self.name}.{variant.name}.{sheet.layer.name}.{sheet.animation.name}"


def lineage(layer: Layer) -> list[Layer]:
    return [*(lineage(layer.parent) if layer.parent else []), layer]


def layer_fields(layer: Layer) -> Fields:
    if layer.parent is None or layer.mount is None:
        return [("parent", NO_PARENT)]
    return [("parent", layer.parent.name), ("mount", layer.mount)]


def variant_fields(variant: Variant, layers: list[Layer]) -> Fields:
    return [
        (layer.name, " ".join(s.animation.name for s in variant.sheets if s.layer == layer))
        for layer in layers
        if any(s.layer == layer for s in variant.sheets)
    ]


def animation_fields(animation: Animation) -> Fields:
    return [
        ("frame_ms", " ".join(str(ms) for ms in animation.frame_ms)),
        ("loop", str(int(animation.loop))),
    ]


def write_manifest(item: Item) -> str:
    layers = item.layers()
    variants = " ".join(variant.name for variant in item.variants)
    sections = [
        section("item", [("version", str(FORMAT_VERSION)), ("variants", variants)]),
        *(section(f"layer {layer.name}", layer_fields(layer)) for layer in layers),
        *(section(f"variant {v.name}", variant_fields(v, layers)) for v in item.variants),
        *(section(f"animation {a.name}", animation_fields(a)) for a in item.animations()),
    ]
    return "\n".join(sections)


def write_item(item: Item, directory: Path) -> dict[str, list[Path]]:
    directory.mkdir(parents=True, exist_ok=True)
    (directory / f"{item.name}.item").write_text(
        write_manifest(item), encoding="utf-8", newline="\n"
    )
    models: dict[str, list[Path]] = {}
    for variant in item.variants:
        for sheet in variant.sheets:
            name = item.sheet_name(variant, sheet)
            paths = [
                directory / f"{name}.{frame:0{FRAME_DIGITS}d}.model"
                for frame in range(len(sheet.frames))
            ]
            for path, model in zip(paths, sheet.frames, strict=True):
                path.write_text(write_model(model, item.look), encoding="utf-8", newline="\n")
            models[name] = paths
    return models
