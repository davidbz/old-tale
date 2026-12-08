# 0009: Indexed sprites, shaded by ramp, in layers

- **Status:** accepted, partly superseded by 0011 (the light curve)
- **Date (UTC):** 2026-12-08
- **Source:** `docs/design/M01-asset-pipeline.md` ("Sprite data", open questions 3 and 7, and the decisions from review), `docs/art-direction.md`, `docs/asset-formats.md`

## Context

Every sprite has to look like it belongs to one set (`docs/BRIEF.md` §3). It has to serve both sides and the colorblind palette, and turrets turn apart from their hulls. M1 had to decide what a sprite's pixels hold, how light picks a color, how a side's color changes, and how parts that turn separately are drawn.

## Decision

- **Sprites are 8-bit indexed images** with the master palette from `data/palette.tbl`. Index 0 is transparent, and a pixel is either transparent or opaque.
- **Light picks a shade inside the material's ramp.** A ramp has 8 shades. The light, scaled from 0 to 7, rounds to the nearest shade, `floor(light × 7 + 0.5)`. A fire-ramp material keeps its one named shade. There is no dither. The owner compared dither everywhere, the nearest shade, and dither only where the light changes, and chose the nearest shade (owner review on #92). The tracer never searches the palette for the nearest color. Effects still dither (`docs/BRIEF.md` §3).
- **One render serves both sides and both palettes.** Faction paint uses the `faction` ramp. The game, and the gallery, repaint a sprite by swapping that ramp's 8 colors for another `[faction]` section's: West, East, or their `_alt` versions in the colorblind palette. Every palette color is unique, so the swap is an exact match.
- **Parts that turn separately are separate layers.** A turret is its own sheet, with its origin at its pivot. The hull's `turret_mount` point gives the pixel where the turret's anchor goes, in every direction. So any hull direction combines with any turret direction, without rendering 32 × 32 frames. The item manifest names each layer's parent and mount. A wreck is one layer, because its turret no longer turns.
- **Shadows are a separate on-or-off sheet.** The game and the gallery draw all of a unit's layer shadows into one mask, then blend it once at 50%, so overlapping layers don't darken twice.
- **PNG files go through SDL3** (`SDL_SavePNG` and `SDL_LoadPNG`). A round-trip test on every build proves that indexed images, their palette, and index 0's transparency survive. No PNG library is vendored.

## Consequences

- One sheet per layer and animation covers every faction and both palettes.
- The color of a pixel depends only on its ramp and its level. Changing a ramp's colors in `data/palette.tbl` restyles every sprite without re-rendering the geometry.
- Without dither, curved surfaces show visible steps between shades. That is the chosen look.
- The game in M2 must compose layers at their mounts and merge shadows before blending, as the gallery already does.
