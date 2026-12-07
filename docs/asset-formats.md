# Asset formats

The files that pass between the asset models (Python), the sprite tracer (C), and the gallery and game that read its output. Every file uses the text-table format of ADR 0007. A reader rejects an unknown section kind, an unknown key, a missing key, and a value of the wrong type. Numbers marked *decimal* have at most 4 fraction digits.

## Coordinates

Model space is in meters. `+x` points forward, `+y` to the model's left, and `+z` up. The origin is the model's pivot. For a hull or a wreck, the origin is on the ground at the model's center. For a turret, it is the turret's pivot.

A model faces direction 0, map north, when its `+x` points north. The 32 directions step clockwise by 11.25° (`docs/art-direction.md`).

## Model file: `*.model`

One file is one frame of one layer of one variant. Python writes it, and the tracer reads it.

```
[model]
version = 1
ground = -1.15

[material hull_paint]
ramp = faction
pattern = camo
pattern_ramp = mud
seed = 17

[part hull]
shape = box
size = 4.6 2.4 1.1
transform = 1 0 0 0 0 1 0 0 0 0 1 0.55
material = hull_paint

[point turret_mount]
kind = mount
at = 0.2 0 1.15
```

| Section | Key | Type | Meaning |
|---|---|---|---|
| `[model]` | `version` | integer | `1` |
| | `ground` | decimal | The height of the ground in model space. `0` for a hull, `-1.15` for a turret whose pivot is 1.15 m up. Shadows fall on this plane. |
| `[material NAME]` | `ramp` | name | A ramp of `data/palette.tbl`, or `faction`. |
| | `pattern` | name | `solid`, `camo`, `mud`, `rust`, or `scorch`. |
| | `pattern_ramp` | name | The ramp of the pattern's second color. Required for `camo`, `mud`, and `rust`. Not allowed for `solid` and `scorch`. |
| | `seed` | integer | Seeds the pattern's noise. |
| | `shade` | integer | Only for the `fire` ramp, and required there: the one shade, 0 to 7, that the material shows. |
| `[part NAME]` | `shape` | name | `box`, `cylinder`, `ellipsoid`, or `wedge`. |
| | `size` | 3 decimals | The full extents along local x, y, and z, each above 0. A cylinder's axis is local z. A wedge is a box whose top face slopes down from the `-x` edge to the `+x` bottom edge. |
| | `transform` | 12 decimals | Local to model space, row by row: `r00 r01 r02 tx r10 r11 r12 ty r20 r21 r22 tz`. The local origin is the shape's center. The matrix must be invertible. |
| | `material` | name | A `[material]` of this file. |
| `[point NAME]` | `kind` | name | `mount` for a child layer's pivot, `fire` or `smoke` for an emitter. |
| | `at` | 3 decimals | The position in model space. |

A file has exactly one `[model]` section, at least one part, and any number of materials and points. Python flattens the part hierarchy before it writes the file.

## Sprite sheet: `NAME.png`, `NAME.shadow.png`, `NAME.sheet`

The tracer renders the model files of one sheet, in frame order, into three files. `NAME` is `ITEM.VARIANT.LAYER.ANIMATION`, for example `light_tank.pristine.turret.fire`.

- **`NAME.png`** is an 8-bit indexed PNG with the master palette. Index 0 is transparent. Columns are the 32 directions, from direction 0 on the left, and rows are the frames. Every cell has the same size.
- **`NAME.shadow.png`** has the same grid. Index 0 is transparent and index 1 is shadow. The game and the gallery draw shadow pixels in the darkest `grey` shade at 50% opacity.
- **`NAME.sheet`** describes the grid:

```
[sheet]
version = 1
directions = 32
frames = 4
cell = 56 48
anchor = 28 36

[point turret_mount]
kind = mount
d00 = 3 -14
d01 = 4 -14
```

| Section | Key | Type | Meaning |
|---|---|---|---|
| `[sheet]` | `version` | integer | `1` |
| | `directions` | integer | `32` |
| | `frames` | integer | The number of rows, 1 or more. |
| | `cell` | 2 integers | A cell's width and height in pixels. |
| | `anchor` | 2 integers | The pixel, inside each cell, where the model's origin projects. The same in every cell. |
| `[point NAME]` | `kind` | name | As in the model file. |
| | `d00` to `d31` | 2 integers | The point's pixel offset from the anchor in that direction, taken from the first frame. `+y` is down. |

A layer that sits on another is drawn with its anchor on the parent's projected `mount` point. For example, the turret's anchor goes on the hull's `turret_mount`.
