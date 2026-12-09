# 0011: The light tank's final look

- **Status:** accepted, amended by 0016 (no outline on ground tiles)
- **Date (UTC):** 2026-12-08
- **Source:** `docs/BRIEF.md` §3, `docs/art-direction.md`, ADR 0009, and the owner's review in chat of the look prototypes

## Context

At 1× the M1 light tank did not read. Its faction color sank into dark shades on every face turned from the sun. Its camo broke the hull into small spots. Its thin parts, such as the barrel, fenders, and skirts, were one or two pixels wide and vanished against the ground. Its damage states looked almost the same as the pristine tank. The owner compared three variants (A, B, and C), two styles (S1 and S2), and three wrecks, rendered by the real tracer. The owner chose style S2 with a blown rust wreck.

## Decision

- **Light picks a shade through a square-root curve.** The shade is `floor(sqrt(direct) × 7 + 0.5)`, where `direct` is the sky and sun light from ADR 0009. The curve lifts the mid-tones, so a faction color still reads on a face turned from the sun. `sqrt` is correctly rounded, so ADR 0008 still holds.
- **Camo patches are about 1.8 m across, where the camo noise falls below 0.3.** The noise blends values from a lattice, so this covers about a tenth of the paint, not 30% (measured 10.7% over 200,000 samples). The faction color stays the main color. Dust patches are 0.6 m across, and rust streaks are 0.12 m wide.
- **Every sprite has a 1-px outline** in the darkest `grey` shade, the ground-shadow shade. An opaque pixel with a transparent 4-neighbour becomes ink, unless it glows or keeps its light. A glowing pixel is a fire-ramp material's shade. Pixels outside the cell count as transparent. The pass changes colors only, never opacity, so its result does not depend on the order it visits pixels.
- **Thin-part rule.** On an axis where a part is at most 2 px thick (`THIN_PART_PIXELS`), the near pixel, the top or the left one, keeps its lit color, and only the far one becomes ink. A 1-px part never becomes ink. Without this rule a 2-px barrel is an all-black stick in directions 4, 12, 20, and 28. A rule that spared only pixels with both opposite neighbours transparent fixed 1-px runs and left those four directions black.
- **Soot** is a fifth weathering kind, for a wreck's engine deck, grille, hatches, cupola, and muffler. It paints `grey` from shade 1 to 4.4 in step with the direct light, so a charred deck keeps its form in a few dark shades. It wins over every other kind.
- **Noise layers are append-only.** Each weathering kind and the camo pattern have a fixed noise layer in one table. A new kind takes the next layer and never moves an existing one. Without the table, adding soot moved the camo layer and changed the camo on every painted sprite.
- **Damage states, shown on the light tank as the pattern for every vehicle:**
  - **Damaged** loses one fender and bends another, hangs one skirt at 14°, and scorches the hull (0.35), the glacis (0.6), and the turret (0.3).
  - **Heavily damaged** also loses its tools and one skirt, scorches more, and burns, with fire and smoke emitters.
  - **The wreck** is one layer. Its turret lies on the ground behind the hull, yawed 145° and rolled 22°. The left track is thrown beside the hull, the hull settles 4° toward that side, and the skirts are gone. Road wheels, sprockets, and idlers stay. All paint turns to the `rust` ramp with no camo. The running gear and the tracks stay burnt steel, `grey` with rust 0.2, so the wheels read against the hull. Soot covers the engine deck, the grille, the hatches, the cupola, and the muffler.

ADR 0009 stays in force, except that the light is now curved before it picks a shade. Its rounding, `floor(level + 0.5)`, is unchanged.

## Consequences

- Every tracer golden image changes once, in its own PR.
- The outline adds one integer pass over each cell, after the cell is traced.
- The full asset build measured 84.6 s and 86.3 s in the prototype, under ADR 0010's 2-minute line.
- A new weathering kind needs a new noise layer at the end of the table.
- The wreck sprite carries its fire emitters and reads as cold rust. The game can show the burning wreck and the cold wreck of `docs/BRIEF.md` §3 from the same sheet, with and without the emitters.
