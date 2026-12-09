# 0016: Ground tiles traced in one direction, without the outline, in lower light

- **Status:** accepted, amends 0011 (the outline)
- **Date (UTC):** 2026-12-09
- **Source:** `docs/BRIEF.md` §5 (item 3) and §6, `docs/design/M02-engine-core.md` (Terrain tiles, open question 2, and item 2 of Decisions from review), ADR 0009, ADR 0011, `docs/asset-formats.md`

## Context

M2 draws a map, so it needs ground tiles for the four terrains of `data/terrain.tbl`: grass, mud, road, and water. The design note offered two choices: trace the tiles with the sprite tracer, or draw flat colored diamonds until M11. Before PR 12, a throwaway prototype traced a 4 m × 4 m slab for each terrain. It composed 4 × 4 patches in four styles: traced with the outline, traced without it, traced without it in lower light, and flat diamonds. The prototype measured three things:
- At direction 0, a 4 m slab projects to the exact 64 × 32 diamond, pixel for pixel.
- The traced patches tile with 0 gaps and 0 overlaps.
- With the outline of ADR 0011, the tile edges form a black grid 2 px wide.

Ground faces the sky, so at full light every flat tile lands on the lightest shade of its ramp, and units lose contrast on it.

The owner compared the patches and chose the third style: traced tiles, with the outline off and the light lowered.

This conflicts with the brief. §5 item 3 says the tracer renders each model from 32 directions, and §6 says the gallery shows all 32. A ground tile is a flat square slab, and its features are scattered at random, so its 32 views are the same slab turned. The map always shows a tile in direction 0, so the other 31 would be sprites that nothing draws.

## Decision

- **Ground tiles come from the tracer,** with the same camera, sun, sky, palette, and materials as every other sprite. `tools/assets/models/terrain.py` builds one item, `terrain`, with one variant per terrain.
- **A tile is drawn in direction 0 alone.** A model file's `[model]` section takes an optional `directions`, `32` by default or `1`. The tracer draws only direction 0 for a model with `1`, sizes the cell for that direction alone, and writes `directions = 1` and only `d00` point offsets in the sheet. Every sheet of an item has the same count. The gallery accepts both counts, and the game's sheet loader, a later M2 PR, must accept both too.
- **An item can turn the outline off.** The optional `outline` key, `1` by default, is `0` for ground tiles. This amends ADR 0011's rule that every sprite has a 1-px outline: every sprite of a unit, prop, or effect still has one, and a ground tile has none, so the map shows no grid.
- **An item can scale its light.** The optional `light_scale` key, a decimal from 0 to 1 and `1` by default, multiplies the light of every material off the `fire` ramp after ADR 0011's square-root curve and before the shade is picked. Ground tiles use `0.62`, the prototype's value, so the ground sits in the middle shades and units stand out on it.
- **Python keeps raised features inside the diamond.** A tile's features, such as grass tufts and road ridges, must project inside the 64 × 32 diamond at direction 0, height included. The prototype found road ridges that spilled past the edge. A model that breaks the rule fails the asset build.
- **Each terrain has four frames,** which the game picks among per tile to hide repetition. They are alternates, not an animation.

Python writes the three keys only when they differ from their defaults, so every existing model file and sprite stays byte for byte the same.

## Consequences

- Units keep their outline and their 32 directions. Ground tiles are the only exception to §5 and §6 of the brief, and the art direction names them as such.
- A tile's shadow sheet repeats the shadows that its features already cast on its own slab. Neither the game nor the gallery draws tile shadows.
- Roads stop short of the tile's corners, because a ridge that runs to the edge would rise past the diamond. A road that joins its neighbors needs another approach, such as flat road marks.
- A new kind of ground is a new variant of `terrain`, and the diamond check covers it.
