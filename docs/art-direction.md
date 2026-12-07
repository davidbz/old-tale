# Art direction

Every sprite, effect, and tile in Old Tale follows this page. Sprites rendered weeks apart must look like one set (`docs/BRIEF.md` §3). The sprite tracer and the asset models read these rules as constants and data, so a change here is a change to them in the same PR.

## The look

Rural Europe in ruins, in the rain. The world is grey, brown, and olive, desaturated, and lit by an overcast sky. Fire, tracers, and muzzle flashes are the only saturated colors. Faction colors are muted accents, not flags.

Nothing is clean. Every model carries mud on its tracks, wheels, and lower body, dust on its upper surfaces, and rust streaks below bolts and hatches. An undamaged vehicle is still dirty. Damage adds scorch, bent parts, and missing parts on top of the dirt.

Surfaces are matte. Wet sheen on surfaces arrives with the weather in M11.

## Camera

- Orthographic, with the camera 30° above the ground. A square on the ground, seen along its diagonal, projects to a diamond twice as wide as it is tall. This is the classic 2:1 dimetric view.
- Every sprite uses this one camera. No sprite is drawn from another angle.
- A model is rendered in 32 directions, 11.25° apart. Direction 0 faces map north, which is the top-right edge of the screen. Directions step clockwise.

## Scale

A tile is 64 × 32 pixels and 4 m on a side. The game displays everything at 2× integer scale, and the camera zooms only in integer steps (§13).

| Measure at 1× | Pixels |
|---|---|
| 1 m along the ground, across the screen | 8√2 ≈ 11.3 |
| 1 m of height | 4√6 ≈ 9.8 |
| 1 m along the ground, into the screen | 4√2 ≈ 5.7 |

Each class of item has a size range. A model outside its range needs a reason in its PR.

| Class | Real size | About, at 1× |
|---|---|---|
| Infantry | 1.6 to 1.9 m tall | 16 to 19 px tall |
| Towed guns | 3 to 6 m long | 34 to 68 px long |
| Vehicles and tanks | 4 to 7 m long | 45 to 80 px long |
| Buildings | 6 to 20 m on a side | 1.5 to 5 tiles |
| Aircraft | 10 to 12 m wingspan | 113 to 136 px wide |

The gallery's calibration item shows a 1.8 m figure and one of each primitive at this scale.

## Light

- One sun for every asset. It shines from the upper left of the screen, 45° to the left of the camera's view direction, at 50° above the ground. Shadows fall toward the lower right.
- The sun is weak, and the sky is strong. The sun gives 35% of the light and the sky gives 65%, so the light is overcast and forms are soft.
- Shadows are soft. Each shaded point sends 16 shadow rays, in one fixed pattern, toward an area light around the sun.
- Shadows on the ground go on a separate shadow sheet, never into the color sheet. The game draws every shadow sheet in one translucent dark color, so shadows from different assets always match.
- Fire-ramp materials glow. Light doesn't change them.

## Palette

`data/palette.tbl` holds the master palette. Every sprite is an 8-bit indexed image that uses it.

- Index 0 is transparent. A pixel is either transparent or opaque. Nothing is half transparent.
- The palette is a list of ramps. Each ramp has 8 shades, from dark to light. The ramps take indices from 1 on, 8 each, in the order the file lists them.
- A material names one ramp. The light at a pixel picks the shade. Between two shades, a 4 × 4 ordered dither mixes them. Pixel art uses dither, never smooth gradients.
- Every color in the file is unique. The gallery swaps colors by exact match, so a repeated color would be swapped by mistake.

| Ramp | Use |
|---|---|
| `grey` | steel, stone, concrete, ash |
| `mud` | earth, mud, dust, wood |
| `olive` | paint, canvas, foliage |
| `rust` | rust, brick, rusted steel |
| `faction` | the faction color, see below |
| `fire` | fire, muzzle flashes, tracers, glowing embers |

A new ramp goes at the end of the list, so existing indices don't move.

## Faction colors

West and East differ in color and in lightness, so players can tell them apart without seeing hue (§3).

- **West** is slate blue, the darker of the two.
- **East** is ochre orange, the lighter. At every shade, East is lighter than West.
- **The alternate palette** in Settings gives West a near-black and East a pale cream. These two differ by lightness alone, so they read apart for every kind of color blindness.

Sprites carry one `faction` ramp. In the file, `[ramp faction]` names the faction whose colors the sprites carry, which is West. The `[faction …]` sections hold each side's 8 shades. The game and the gallery repaint a sprite by replacing those 8 colors. One render then serves West, East, and both palettes.

On the minimap, each faction also gets a hatch pattern, so color is never the only cue (§3, from M7).

## Pixel rules

- A sprite pixel is opaque when the model covers at least half of it. Edges stay crisp, with no anti-aliasing.
- Sprites have no outlines. The light and the shadow sheet separate an item from the ground.
- Effects, from M3, follow §3. They use hand-timed frames, not smooth fades, and a hot bright core that turns to dark smoke. Timings stay short.
