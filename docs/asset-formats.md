# Asset formats

These are the files that pass between the asset models (Python), the sprite tracer (C), and the gallery and game that read the tracer's output, and the command stream that records a match. Every file uses the text-table format of ADR 0007. A reader rejects an unknown section kind, an unknown key, a missing required key, and a value of the wrong type. `src/core/tbl.h` reads each type in C. A value out of range is `OT_ERR_TBL_RANGE`, and any other bad value is `OT_ERR_TBL_VALUE`. `core_tbl_names` reads a list of names, and `core_tbl_list_count` counts the values of a list whose length the file sets. `[item]`, `[model]`, `[sheet]`, and `[stream]` take no name. Every other section requires one.

## Value types

| Type | Grammar |
|---|---|
| name | `a` to `z`, `0` to `9`, and `_`, at least one character |
| integer | `-?[0-9]+`, with no leading zero and no `-0`, from `-INT64_MAX` to `INT64_MAX` |
| decimal | `-?[0-9]+(\.[0-9]{1,4})?`, with no leading zero in the whole part and no `-0`. `1` and `-1.15` are decimals. `+1`, `.5`, and `1.` are not. Read as an integer times 10⁴, in the same range. |
| color | 6 lowercase hex digits, such as `161718` |
| list | 1 to 32 values of one type, separated by single spaces. The table gives the count, or the rule that fixes it. |

## Coordinates

- Model space is in meters. `+x` points forward, `+y` to the model's left, and `+z` up, which makes a right-handed frame.
- The origin is the model's pivot. For a hull or a wreck, it is on the ground at the model's center. For a turret, it is the turret's pivot.
- **Directions.** A model faces direction 0, map north, when its `+x` points north. Direction `d` turns the model by `d × 11.25°` clockwise, seen from above. Direction 8 faces map east, which is down and to the right on screen (`docs/art-direction.md`).

## Item manifest: `ITEM.item`

Python writes one manifest per item. The gallery and the game read it to find every sheet of the item. Each sheet's files are named `ITEM.VARIANT.LAYER.ANIMATION`, where each of the four parts is a name. Python writes the model file of each frame of a sheet as `ITEM.VARIANT.LAYER.ANIMATION.FRAME.model`, with `FRAME` counted from `00` in two digits.

```
[item]
version = 1
variants = pristine damaged heavily_damaged wreck

[layer hull]
parent = none

[layer turret]
parent = hull
mount = turret_mount

[layer wreck]
parent = none

[variant pristine]
hull = idle move
turret = idle fire

[variant wreck]
wreck = idle

[animation fire]
frame_ms = 40 60 80 120
loop = 0
```

| Section | Key | Type | Meaning |
|---|---|---|---|
| `[item]` | `version` | integer | `1` |
| | `variants` | list of names | Every variant, in display order, each named once. Each one has a `[variant]` section. |
| `[layer NAME]` | `parent` | name | Another layer, or `none`. No layer is named `none`. Following the parents from any layer ends at `none`, so no layer is its own ancestor. |
| | `mount` | name | Required when `parent` isn't `none`: the parent's `mount` point that this layer's anchor sits on. |
| `[variant NAME]` | one key per layer | list of names | The layer's animations in this variant, each named once. A layer drawn in the variant has a key here. A variant draws at least one layer, and it draws a child layer only together with the child's parent. |
| `[animation NAME]` | `frame_ms` | list of integers | Each frame's duration in milliseconds, above 0. The count equals the frame count of every sheet of this animation, from 1 to 32. |
| | `loop` | integer | `1` when the animation repeats, `0` when it plays once. |

The game advances `move` by the distance a unit travels, not by time. `frame_ms` only sets the gallery's playback speed for it.

Python writes each list of the manifest with 1 to 32 values: `variants`, a layer's animations in a variant, and `frame_ms`.

The game reads an item of at most 8 layers, 16 animations, and 64 sheets, counting one sheet per animation of each layer in each variant.

## Model file: `*.model`

One file is one frame of one layer of one variant. Python writes it, and the tracer reads it.

```
[model]
version = 1
ground = -1.15

[material hull_paint]
ramp = faction
pattern = camo
pattern_ramp = olive
seed = 17
mud = 0.6
dust = 0.3
rust = 0.2
scorch = 0
soot = 0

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
| | `ground` | decimal | The height of the ground in model space. It is `0` for a hull. For a turret, it is minus the z of the parent's mount point, for example `-1.15`. Shadows fall on this plane. |
| | `directions` | integer | Optional, `32` by default: the directions the tracer draws, `32`, or `1` for direction 0 alone. A ground tile has `1` (ADR 0016). |
| | `outline` | integer | Optional, `1` by default. `0` turns off the 1-px outline of ADR 0011, as a ground tile does (ADR 0016). |
| | `light_scale` | decimal | Optional, `1` by default: from 0 to 1, a factor on the light of every material that isn't on the `fire` ramp, after the square-root curve of ADR 0011 and before the shade is picked. A ground tile has `0.62` (ADR 0016). |
| `[material NAME]` | `ramp` | name | A `[ramp]` of `data/palette.tbl`. The tracer rejects a ramp that the palette lacks when it loads the palette. |
| | `pattern` | name | `solid` or `camo`. It must be `solid` when `ramp` is `fire`. |
| | `pattern_ramp` | name | Required for `camo`, and not allowed for `solid`: the ramp of the camo's second color. It can't be `fire`. |
| | `seed` | integer | From 0 to 2147483647. Seeds the material's noise. |
| | `mud`, `dust`, `rust`, `scorch`, `soot` | decimal | Required unless `ramp` is `fire`, and not allowed when it is. Each is an amount from 0 to 1. Mud uses the `mud` ramp and gets heavier toward the ground, measured in model space. Dust uses the light shades of `mud` on upward-facing surfaces. Rust uses the `rust` ramp in streaks that run down. Scorch darkens toward the bottom of the `grey` ramp. Soot paints dark `grey` shades that follow the light, and wins over every other kind. Each kind and the camo pattern draw on their own noise layer, and a new kind takes the next layer, so no existing pattern moves. |
| | `shade` | integer | Required when `ramp` is `fire`, and not allowed otherwise: the one shade, from 0 to 7, that the material shows. |
| `[part NAME]` | `shape` | name | `box`, `cylinder`, `ellipsoid`, or `wedge`. |
| | `size` | 3 decimals | The full extents of the shape's bounding box along local x, y, and z. Each is above 0. A cylinder's axis is local z, and unequal x and y sizes make it elliptical. A wedge is its bounding box cut by the plane through the top edge at `x = -size_x / 2` and the bottom edge at `x = +size_x / 2`. It keeps the half that rests on its base, the local points where `size_z · x + size_x · z ≤ 0`: the back face at `x = -size_x / 2` is full height, and the slope falls to the bottom edge at `x = +size_x / 2`. |
| | `transform` | 12 decimals | `r00 r01 r02 tx r10 r11 r12 ty r20 r21 r22 tz`, row by row. A local point maps to model space as `p_model = R · p_local + t`, with column vectors. The local origin is the center of the shape's bounding box. Python writes `R` from rotations, with four fraction digits, so it is close to orthonormal but not exactly. The tracer accepts any linear map that meets these rules, shear included. It rejects an entry of `R` below -1 or above 1. It computes the determinant of `R` exactly, on the entries as integers times 10⁴, and rejects a matrix whose determinant is 0 or less. It transforms normals by the inverse transpose of `R`. |
| | `material` | name | A `[material]` of this file. |
| `[point NAME]` | `kind` | name | `mount` for a child layer's pivot, `muzzle` for a gun's muzzle, or `fire` or `smoke` for an emitter. |
| | `at` | 3 decimals | The position in model space. |

A file has exactly one `[model]` section, from 1 to 64 parts, at most 32 materials, and at most 32 points. Python flattens the part hierarchy before it writes the file.

The tracer sees one layer at a time, so Python checks the rules that span layers:

- A layer with no parent has `ground = 0`.
- In a variant, every frame of every sheet of a child layer's parent has the child's `mount` point, of kind `mount`. Rounded to 4 fraction digits, the point's `at` is the same in all of those frames, in x, y, and z.
- A child layer's `ground` equals minus the z of that point.

Python writes `directions`, `outline`, and `light_scale` only when they differ from their defaults, with one value for every model of an item. It writes each decimal rounded half away from zero to 4 fraction digits, so `0.03125` is written `0.0313` and `-0.03125` is written `-0.0313`. Python also rejects a number that the tracer would read as out of range, and a model with more parts, materials, or points than the tracer holds.

## Running the tracer

```
old-tale-spritetracer PALETTE OUTDIR NAME MODEL...
```

The tracer reads the master palette from `PALETTE` and the model files of one sheet, in frame order. It writes `OUTDIR/NAME.png`, `OUTDIR/NAME.shadow.png`, and `OUTDIR/NAME.sheet`, and exits 0.

Every frame must have the same `ground`, the same `directions`, and the same point names and kinds. On any error, the tracer prints the error once to stderr, writes no file, and exits non-zero.

## Sprite sheet: `NAME.png`, `NAME.shadow.png`, `NAME.sheet`

- **`NAME.png`** is an 8-bit indexed PNG with the master palette. Index 0 is transparent, with color `000000`. Columns are the sheet's directions, from direction 0 on the left, and rows are the frames. Every cell has the same size, which holds the model in those directions only. The image is `directions × cell width` pixels wide and `frames × cell height` pixels tall.
- **`NAME.shadow.png`** has the same grid and the same master palette. It uses only index 0, transparent, and index 1, the darkest `grey` shade. The cell size fits both the model and its ground shadow.
- **PNG chunks.** In both PNGs, `IHDR` gives bit depth 8, color type 3 (indexed), and compression, filter, and interlace method 0. `PLTE` is exactly the master palette, `1 + 8 × ramps` colors. `tRNS` gives index 0 alpha 0, and alpha 255 to any other index it lists, so every other index is opaque. There's no `gAMA`, `sRGB`, `iCCP`, or `cHRM` chunk, so a browser shows the palette's colors unchanged. Every pixel's index is below the length of `PLTE`. Every chunk's CRC is correct, and `IEND` is the last chunk. The gallery rejects a sheet that breaks any of these rules.
- **Drawing shadows.** The game and the gallery draw the shadow pixels of all of a unit's layers into one mask first, then blend the mask once at 50% opacity, so overlapping layers don't darken twice.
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
| | `directions` | integer | `32`, or `1` for a sheet of direction 0 alone. Every sheet of an item has the same count. |
| | `frames` | integer | The number of rows, from 1 to 32. |
| | `cell` | 2 integers | A cell's width and height in pixels, each from 1 to 512, the tracer's largest cell. |
| | `anchor` | 2 integers | A pixel, counted from the cell's top-left corner with `+y` down, each from -512 to 512. The tracer shifts the projection so that the model's origin falls on this pixel's top-left corner, in every cell. |
| `[point NAME]` | `kind` | name | As in the model file. |
| | `d00` to `d31` | 2 integers | One key per direction of the sheet, `d00` alone when it has 1: the point's offset in whole pixels from the anchor in that direction, with `+y` down. It is taken from the first frame and rounded half away from zero. Each is from -512 to 512. |

A child layer is drawn with its anchor on the parent's projected `mount` point, which the manifest names. For example, the turret's anchor goes on the hull's `turret_mount`.

## Palette: `data/palette.tbl`

The master palette of `docs/art-direction.md`. The tracer reads it to color the sheets, and the gallery reads it to check each PNG and to repaint the faction ramp.

```
[palette]
version = 1
[ramp grey]
shades = 161718 2d3033 45484e 5c6168 747a83 8e949b a9adb3 c4c6ca
[ramp faction]
faction = west
[faction west]
shades = 060a0e 0e1621 162233 1e2f45 263b58 2d486a 35547c 3d618f
[faction west_alt]
shades = 060609 0f1017 181925 202333 292c40 32364e 3b3f5c 44496a
```

| Section | Key | Type | Meaning |
|---|---|---|---|
| `[palette]` | `version` | integer | `1` |
| `[ramp NAME]` | `shades` | 8 colors | The ramp's shades, from dark to light. Each ramp has either `shades` or `faction`. |
| | `faction` | name | A `[faction]` section, whose shades fill this ramp. Exactly one ramp has this key. |
| `[faction NAME]` | `shades` | 8 colors | One side's shades. Every `[faction]` section is a faction that a sprite can be repainted in, the `_alt` sections included. |

The master palette is index 0, `000000`, then the 8 shades of each ramp in the order the file lists the ramps. It has `1 + 8 × ramps` colors. Every color in the file is unique, and none is `000000`. The file has at most 31 ramps, so the master palette fits the 256 colors of an indexed PNG, and at most 8 factions.

## Command stream: `NAME.cmds`

The commands of a match, tick by tick, behind a header that says what they were recorded on. The game writes one for every E2E run, M9's replays extend it, and `tests/determinism/` replays one in CI (ADR 0013). `sim_stream_parse` in `src/sim/stream.c` reads it, and `sim_stream_write` writes it. `sim_stream_header_parse` reads the header alone, so a caller can load the map and tables it names first. What the writer writes reads back to the same stream, and writing that stream again gives the same bytes.

```
[stream]
version = 1
game = 0.1.0
tables = 7ebeb9ae8b464cfa
map = pond
seed = 000000000000beef
players = 2
cheats = 1
start = 2026-12-09T00:00:00.000Z

[tick 0]
c0_player = 0
c0_kind = spawn
c0_unit = light_tank
c0_target = 1 9
c1_player = 1
c1_kind = spawn
c1_unit = rifleman
c1_target = 15 11

[tick 5]
c0_player = 0
c0_kind = move
c0_units = 0:1 1:1
c0_target = 12 5
```

| Section | Key | Type | Meaning |
|---|---|---|---|
| `[stream]` | `version` | integer | `1` |
| | `game` | text | The version of the game that recorded the stream. |
| | `tables` | 16 lowercase hex digits | `sim_tables_hash` of the terrain and unit tables the stream was recorded on. |
| | `map` | name | The map. |
| | `seed` | 16 lowercase hex digits | The match seed. |
| | `players` | integer | 1 to 4. |
| | `cheats` | integer | `1` when the match has cheats on, `0` when it has them off. |
| | `start` | time | When the match started, in UTC, as `core_time_format` writes it: `YYYY-MM-DDTHH:MM:SS.mmmZ`, with the month from 01 to 12, the day from 01 to 31, the hour from 00 to 23, and the minute and second from 00 to 59. |
| `[tick N]` | `cI_player` | integer | The player who gives command `I`, from 0 to 255. |
| | `cI_kind` | name | `spawn`, `stop`, `destroy`, or `move`. |
| | `cI_unit` | name | Spawn only. A unit type of the unit table. |
| | `cI_units` | list of handles | Stop, destroy, and move. 1 to 64 handles, each `INDEX:GENERATION`, with the index from 0 to 4095 and the generation from 1 to 65535. |
| | `cI_target` | 2 integers | Spawn and move. A tile, x then y, from 0 to 255. |

- `[stream]` comes first and takes no name. Its keys come in the order of the table.
- Each `[tick N]` section follows in increasing order of `N`, an integer from 0 to 4294967295. Its commands apply in the step that starts at tick `N`. A tick without commands has no section.
- A tick section holds 1 to 64 commands, numbered from `c0` in order. Each command's keys come in the order of the table, and a command has only the keys of its kind.
- A key out of its place is an unknown key.
- `sim_stream_parse` takes the map, the terrain table, and the unit table to replay the stream on. A `tables` that isn't their `sim_tables_hash` fails at its line.
- Every command passes `sim_command_check` against the map, the unit table, and `players`. A command that fails the check fails at its first line.
