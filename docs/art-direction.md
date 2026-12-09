# Art direction

Every sprite, effect, and tile in Old Tale follows this page. Sprites rendered weeks apart must look like one set (`docs/BRIEF.md` §3). The sprite tracer and the asset models read these rules as constants and data, so a change here is a change to them in the same PR.

## The look

Rural Europe in ruins, in the rain. The world is grey, brown, and olive, desaturated, and lit by an overcast sky. Fire, tracers, and muzzle flashes are the only saturated colors.

The season is the turn of autumn into winter. Old snow lies in patches among the mud and the scorched earth, thawing in the rain. Snow sits where it would survive: in hollows, along hedgerows and walls, on the shaded side of ruins, and on rubble. It is never on units, because engines are hot and units move. Snow is grey and dirty, never pure white, so fire stays the brightest thing on the map. Faction colors are accents, not flags.

Nothing is clean. Every model carries mud on its tracks, wheels, and lower body, dust on its upper surfaces, and rust streaks below bolts and hatches. An undamaged vehicle is still dirty. Damage adds scorch, bent parts, and missing parts on top of the dirt.

The tracer paints dirt from noise of each material's seed. Where two kinds overlap, the first in this list wins:
- Soot turns the deck and hatches charcoal grey.
- Scorch turns the surface grey, darker as its amount grows.
- Mud fades out 1.2 m above the ground.
- Dust takes the light half of the mud ramp in patches about 0.6 m across, and settles more on surfaces that face up.
- Rust runs down the model in streaks about 0.12 m wide and 0.5 m long.

Damage must read at 1×, so each state changes the silhouette as well as the paint. The light tank sets the pattern for every vehicle (ADR 0011):
- **Damaged:** one fender lost and another bent, one skirt hanging, and the hull, the glacis, and the turret scorched.
- **Heavily damaged:** also the tools and one skirt lost, more scorch, and fire and smoke.
- **Wreck:** one layer, with the turret blown off onto the ground behind the hull and a track thrown beside it, and the hull settled toward that side. All paint turns to rust with no camo, the running gear stays burnt steel so the wheels read, and soot covers the deck and hatches.

Surfaces are matte. Wet sheen on surfaces arrives with the weather in M11.

## Camera

- Orthographic, with the camera 30° above the ground. A square on the ground, seen along its diagonal, projects to a diamond twice as wide as it is tall. This is the classic 2:1 dimetric view.
- Every sprite uses this one camera. No sprite is drawn from another angle.
- A model is rendered in 32 directions, 11.25° apart. Direction 0 faces map north, which points up and to the right on screen, along a tile edge. Directions step clockwise.
- A ground tile is rendered in direction 0 alone. A 4 m slab then projects to the 64 × 32 diamond exactly, so tiles meet with no gap and no overlap (ADR 0016).

## Scale

A tile is 64 × 32 pixels and 4 m on a side. Sprites are drawn at 1×. The default zoom is 2×, and zoom steps are 1×, 2×, and 3× only (§13). The UI has its own integer scale (§4.7).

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
| Vehicles and tanks | 4 to 7 m long | 45 to 79 px long |
| Buildings | 6 to 20 m on a side | 1.5 to 5 tiles |
| Aircraft | 10 to 12 m wingspan | 113 to 136 px wide |

The gallery's calibration item shows a 1.8 m figure and one of each primitive at this scale.

## Light

- One sun for every asset. It stands in map west, 50° above the ground, which is the upper left of the screen. Shadows fall toward the lower right.
- The sun is weak, and the sky is strong. The sun gives 35% of the light and the sky gives 65%, so the light is overcast and forms are soft. The sky lights a surface by the share of the sky it faces: all of it facing up, half on a wall, and none facing down.
- Ground faces the whole sky, so at full light it would land on the lightest shade. Ground tiles take 62% of the light, so the ground sits in the middle shades and units stand out on it (ADR 0016).
- Shadows on the model are soft. Each shaded point sends 16 shadow rays, in one fixed pattern, toward a round area light 10° across, centered on the sun. The share of rays that reach the light scales the sun's light at that point.
- Shadows on the ground go on a separate shadow sheet, never into the color sheet. A ground pixel is in shadow when at least half of its 16 rays are blocked, so the shadow sheet is on or off. The game draws every shadow sheet in the darkest `grey` shade at 50% opacity, so shadows from different assets always match.
- Fire-ramp materials glow. Light doesn't change them. Each fire-ramp material names the one shade it shows.

## Palette

`data/palette.tbl` holds the master palette. Every sprite is an 8-bit indexed image that uses it.

- Index 0 is transparent, with the color `000000`. A sprite-sheet pixel is either transparent or opaque. Effects blend as §4.4 says: additive for flashes and fire, alpha for smoke.
- The palette is a list of ramps. Each ramp has 8 shades, from dark to light. The `[ramp …]` sections take indices from 1 on, 8 each, in the order the file lists them. `[faction …]` sections take no indices.
- A material names one ramp. The light at a pixel picks the shade, from the darkest with no light to the lightest in full sun and sky. The square root of the light, scaled from 0 to 7, rounds to the nearest shade, so an evenly lit face is one solid color. The square root lifts the mid-tones, so a faction color still reads on a face turned from the sun (ADR 0011). Sprites use no dither. Effects still dither instead of using gradients (`docs/BRIEF.md` §3).
- A camo material shows its second ramp in patches about 1.8 m across, where the noise falls below 0.3. That covers about a tenth of the paint, so the material's own ramp stays the main color. The patches come from noise of the material's seed in the part's own space, so they move and turn with the part.
- Every color in the file is unique. The gallery swaps colors by exact match, so a repeated color would be swapped by mistake.

| Ramp | Indices | Use |
|---|---|---|
| `grey` | 1 to 8 | steel, stone, concrete, ash |
| `mud` | 9 to 16 | earth, mud, dust, wood |
| `olive` | 17 to 24 | paint, canvas, foliage |
| `rust` | 25 to 32 | rust, brick, rusted steel |
| `faction` | 33 to 40 | the faction color, see below |
| `fire` | 41 to 48 | fire, muzzle flashes, tracers, glowing embers |
| `snow` | 49 to 56 | old snow and slush, on ground and props only |

Indices 57 to 255 are unused.

A new ramp goes at the end of the list, so existing indices don't move.

## Faction colors

West and East differ in color and in lightness, so players can tell them apart without seeing hue (§3).

- **West** is slate blue, the darker of the two.
- **East** is ochre, the lighter. At every shade, East has at least 3:1 contrast over West (WCAG relative luminance).
- **The alternate palette** in Settings gives West a dark navy and East a pale cream. These two differ mostly by lightness, at least 7:1 at every shade, so they read apart for every kind of color blindness.

Sprites carry one `faction` ramp. In the file, `[ramp faction]` has no shades of its own. Its `faction` key names the faction whose shades fill indices 33 to 40, which is West. Each `[faction …]` section holds one side's 8 shades. A name ending in `_alt` is that side's shades in the alternate palette. The game and the gallery repaint a sprite by replacing those 8 colors. One render then serves West, East, and both palettes.

On snow, the lighter East shades come close to the snow's lightness. Two things keep a unit readable there. Snow is cool blue-grey, while both East palettes are warm. Every unit also has a dark outline and sits on its own dark ground shadow, which separate it from any ground.

On the minimap, each faction also gets a hatch pattern, so color is never the only cue (§3, from M7).

## Pixel rules

- A sprite-sheet pixel is opaque when the model covers at least half of it. Edges stay crisp, with no anti-aliasing.
- Every sprite except a ground tile has a 1-px outline in the darkest `grey` shade, the ground-shadow shade. On ground tiles, the outline would draw a black grid over the map (ADR 0016). An opaque pixel with a transparent neighbour above, below, left, or right becomes ink. Fire-ramp pixels glow and are never ink. Pixels past the edge of the cell count as transparent.
- A thin part keeps its light. Where a part is at most 2 px thick along a row or a column, its near pixel, the top or the left one, keeps its color, and only the far one becomes ink. A 1-px part is never ink. Without this, a 2-px barrel turns into a black stick.
- Effects, from M3, follow §3. They use hand-timed frames, not smooth fades, and a hot bright core that turns to dark smoke. Timings stay short.
