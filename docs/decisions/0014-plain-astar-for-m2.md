# 0014: Plain A* and group destination tiles for M2

- **Status:** accepted
- **Date (UTC):** 2026-12-09
- **Source:** `docs/BRIEF.md` §13 (Pathfinding), `docs/design/M02-engine-core.md` (Pathfinding, Movement, and item 1 of Decisions from review), #114, #115, #139

## Context

§13 settles pathfinding: hierarchical A* on the tile grid with a cost map per movement class, one flow field for a group ordered to the same point, and simple local steering. M2's maps are at most 32 × 24, and M2 moves one tank or a few. The design note proposed plain A* and a separate destination tile per unit for M2. The owner approved that on #114 and asked that the migration not be forgotten. Issue #115 tracks the hierarchy, the flow fields, and steering for M4, where the roster and larger maps need them. Deferring part of a settled decision needs an ADR.

## Decision

1. **Plain A\*,** one search per unit (`src/sim/path.c`). It moves 8 ways, never diagonally past an impassable tile, and charges 10 or 14 times the cost of the tile entered. The heuristic is octile distance times the class's cheapest tile. Ties break on f, then h, then tile index. When the target can't be reached, the path ends on the reachable tile nearest it.
2. **Regions.** `sim_init` labels each class's connected regions with one flood fill per class, through shared sides. A* steps diagonally only when both tiles beside the step are passable, so the sides reach the same tiles. When the target lies outside the start's region, the search scans the region for the tiles nearest the target and stops once it has closed them all, so the answer is the same as a full flood.
3. **A path is a row of a pool.** Each entity keeps up to `SIM_PATH_MAX` (128) waypoints in `sim_state`, so an order allocates nothing. A longer path keeps its first 128 waypoints, and the unit plans again from the last one when it gets there.
4. **Destination tiles stand in for flow fields.** A move order hands each of its units its own tile, in the order of the command's handles. The tiles come ring by ring around the target. Within a ring, the tiles nearest the target come first, and ties go clockwise from north. A unit gets a tile only if the tile is in the unit's own region and no earlier unit of the same order has it. The rings start at the target even when nothing can cross it, so a group sent into a pond or a river gathers on its own bank. Once every tile of the unit's region is claimed, the unit heads for the target itself.
5. **No steering.** Units pass through each other on the way. Only where they stop differs.

## Consequences

- **Speed.** #139 measured A* on 256 × 256 maps, as the median of 7 runs at -O2:

  | case | clang | gcc |
  |---|---|---|
  | open field, corner to corner | 0.030 ms | 0.032 ms |
  | serpentine | 1.02 ms | 1.07 ms |
  | impassable far corner | 3.65 ms | 5.04 ms |
  | random costs 1 to 10 | 4.66 ms | 6.15 ms |

- **Tick cost.** The cost of the `sim_step` that applies the orders, as the median of 7 runs at clang -O2 with asserts off. An order of more than 64 units goes out as several commands.

  | tick | cost |
  |---|---|
  | 300 units ordered at once on `crossroads_small` | 6.7 ms |
  | 64 units ordered at once on `crossroads_small` | 1.4 ms |
  | a tick while 300 units drive on `crossroads_small` | 0.004 ms |
  | 300 units ordered across an open 256 × 256 field | 8.1 ms |
  | 64 units ordered onto an island they can't reach, 256 × 256 | 1.7 ms |
  | 300 units ordered onto the same island | 7.8 ms |

- **Unreachable targets no longer flood.** A click on water, an island, or the far bank of a river hands each unit a tile in its own region, so every unit plans a path to a tile it can reach. A search for a tile outside the start's region, such as the target of a unit that found no free tile, scans the map once for the region's tiles nearest the target. It then searches only until those tiles are closed. Before regions, the island orders above cost 237 ms for 64 units and 1112 ms for 300.
- **Known limits.** Claims reset with each command. A selection of more than 64 units goes out as several commands, so its units can stop on the same tiles, and so can two groups ordered to one point. 300 units planning in one tick take more than §4.5's 5 ms tick budget. Spreading the planning over ticks is #115's job.
- **Groups.** A group of n units costs n searches, and its units overlap on the way. A flow field would cost one search per group, and steering would keep the units apart.
- **Migration.** #115 replaces items 1, 4, and 5 in M4, measured against M3's benchmark. The move command, the move states, and the step order stay.
