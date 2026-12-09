# M2: Engine core

M2 is done when the sandbox shows a test map through an isometric camera, a light tank can be selected and ordered to move around obstacles, the simulation is deterministic and proven so in CI, and the E2E harness runs a smoke suite against the shipped sandbox on Linux, Windows, and macOS (`docs/BRIEF.md` §11). This note sets the data layout, the module boundaries, the file formats, the tests, and the stack of PRs. The open questions at the end need your answer before code starts.

## Goal and scope

In scope, from the M2 row of §11 and the sections it points to:

- Fixed-point math, a seeded PRNG, and arenas in `src/core/` (§4.2, §4.3).
- The simulation: `sim_state`, entity pools, a fixed 20 Hz step, and a state hash (§4.3).
- A tile map with a cost map per movement class, and a test map that loads instantly (§7, §13).
- A* pathfinding and move orders (§2.3 Move and Stop, §13).
- The command stream file and a determinism test in CI (§9.3 level 3).
- The renderer: isometric camera, integer zoom steps, terrain, depth-sorted units with shadows and turrets, read from a snapshot (§4.4, §13).
- Selection: click, box drag, and double-click, and the right-click move order (§2.2).
- The E2E harness: scripted input, the read-only query API, screenshots, golden comparison, video, and the smoke suite on three operating systems (§9.4).
- The guardrail rule for E2E timeouts (§14).

Out of scope:

- Combat, damage, fog of war, and the benchmark. They arrive in M3.
- Hierarchical A*, shared flow fields, and local steering. See open question 1.
- Attack-move, patrol, queues, stances, control groups, and the full hotkey table. They arrive in M6. M2 binds only the camera keys, through the table that M6 grows.
- Text, the font, and the strings table. M2 draws no text.
- The menu. The smoke suite's "open the menu" step waits for M9's menu (open question 6).

## Modules and data flow

```
SDL events ─┐
            ├─► plat_input (SDL or script) ─► ui ─► sim_command_list ─► sim_step ─► sim_state
.scn file ──┘                                  ▲                                     │
                                               │                       sim_snapshot  ▼
                                               └──── ren (camera, picking) ◄──── snapshot pair
```

| Folder | Prefix | Holds |
|---|---|---|
| `src/core/` | `core_` | `core_fx` (fixed point), `core_rng` (PCG32), `core_arena`, `core_time` (UTC ISO 8601) and `core_log` (levels, UTC timestamps), the existing `core_tbl` and `core_str`, and `core_palette`, moved from the tracer |
| `src/sim/` | `sim_` | `sim_state`, pools, `sim_step`, commands, map grid, pathfinding, movement, hash, snapshot, query API, and the parsers that build sim inputs from text |
| `src/render/` | `ren_` | sheet and item loading, faction palette swap, camera, terrain and unit drawing, picking |
| `src/ui/` | `ui_` | selection state, box drag, orders from mouse input |
| `src/platform/` | `plat_` | `main`, the frame loop, the input-source interface and its two sources, the scenario runner, screenshots, file reading |

Every prefix already exists in `tools/lint/prefixes.py`, which lowercases each public name and requires its folder's prefix, so the state type is `sim_state`, not `SimState`. The sim's parsers read text from a buffer that the caller passes in, so they do no I/O and stay inside the sim rules. `src/platform/` reads every file.

**`core_palette`.** The renderer needs the faction ramps from `data/palette.tbl`, and the tracer already parses that file. The PR that needs it moves the parser from `tools/spritetracer/` to `src/core/`, moves the tracer onto it, and deletes the old copy in the same PR. Every test file, fuzz source, corpus folder, and ctest name stays where it is and keeps its name. A fuzz target's name comes from its corpus folder (`.github/scripts/run-fuzzers.sh`), so `palette` stays `palette`. Nothing under `tests/` is deleted and no test is unregistered, so the guardrail has nothing to flag.

## Fixed point and randomness

- **`core_fx`** is `int32_t` Q16.16. Map positions are in tiles, so a 256-tile map uses 9 of the 15 integer bits, and a position resolves to 1/65536 of a tile.
- **Angles** are `uint16_t` binary angles, where 65536 is a full turn, so wraparound is free. Sine and cosine come from a 1024-entry quarter-wave table of Q16.16 values, in a committed generated file, `src/core/fx_sin_table.inc`. `tools/gen_fx_tables.py` writes it. A unit test outside the sim checks every entry against `sin()` to within 1 LSB, and a `py_lint` test checks that the committed file matches the generator.
- **Square roots** use an integer bit-by-bit `isqrt` over `uint64_t`, which is exact, so the sim needs no table for it. `.claude/rules/sim.md` says square roots come from lookup tables. The rule's aim is a result that is the same everywhere, and an exact integer root meets it with no table. PR 2 changes the rule to say so.
- **Heading frame.** Heading 0 faces map north, which is −y on the grid, and headings turn clockwise, as sprite directions do (`docs/art-direction.md`, `docs/asset-formats.md`). A unit at heading `h` steps by `dx = sin h`, `dy = −cos h`.
- **Sprite direction** is the heading rounded to one of 32 steps: `((heading + 1024) >> 11) & 31`. The mask maps headings from 64512 up back to direction 0.
- **`core_rng`** is PCG32 (64-bit state, 32-bit output). Its state lives in `sim_state`, and the match seed sets it. M2 draws no random numbers in gameplay, but the hash covers the state from the start.
- **`core_arena`** is a bump allocator over one block that the caller owns. `main` takes the sim's block once, at match load. The sim never allocates.

## Simulation

### `sim_state`

`sim_state` is a plain struct with fixed capacities. The caller allocates it once, and `sim_init` fills it from a `sim_match` description: the map, the unit table, the seed, the player count, and whether cheats are on.

```c
enum { SIM_MAX_ENTITIES = 4096, SIM_MAX_PLAYERS = 4, SIM_PATH_MAX = 128 };

typedef struct sim_entity { uint32_t bits; } sim_entity;  /* index: low 16, generation: high 16 */

typedef struct sim_entities {            /* hot: read every tick */
	core_fx  x[SIM_MAX_ENTITIES], y[SIM_MAX_ENTITIES];
	uint16_t heading[SIM_MAX_ENTITIES];
	uint8_t  move_state[SIM_MAX_ENTITIES];   /* idle, turning, moving */
	uint16_t path_next[SIM_MAX_ENTITIES], path_len[SIM_MAX_ENTITIES];
	/* cold: read on orders, spawns, and queries */
	uint16_t generation[SIM_MAX_ENTITIES];
	uint8_t  alive[SIM_MAX_ENTITIES], owner[SIM_MAX_ENTITIES], unit_type[SIM_MAX_ENTITIES];
	uint32_t serial[SIM_MAX_ENTITIES];       /* spawn order, never reused */
	uint16_t free_list[SIM_MAX_ENTITIES];
	int32_t  free_count;
} sim_entities;
```

Paths live in one pool of `SIM_MAX_ENTITIES × SIM_PATH_MAX` tile indices, a row per entity, so there is no allocation per order. A path longer than `SIM_PATH_MAX` waypoints after simplification keeps its first `SIM_PATH_MAX`, and the unit plans again when it reaches the last one. The real field list is settled in the PR. The split between hot and cold data is the rule.

The 4096 capacity covers §4.5's 300 units plus M3's projectiles and effects, with room to spare. A spawn into a full pool is a rejected command (below), not an `assert`.

### The step

```c
void sim_step(sim_state *state, const sim_command_list *commands);
```

In order: apply the commands, plan paths for new orders, turn and move each unit, then advance the tick. Each system is a plain function over the arrays, in index order. `sim_hash` runs FNV-1a 64 over every field array and the PRNG, field by field, never over struct padding.

### Commands

A command is `{ player, kind, entities[], target }`, with up to `SIM_COMMAND_MAX_ENTITIES = 64` entity handles. M2 has three kinds:

- **`SIM_CMD_MOVE`**: the listed entities move to a target tile.
- **`SIM_CMD_STOP`**: the listed entities stop.
- **`SIM_CMD_SPAWN`**: a cheat that spawns a unit type for a player at a tile. It applies only when `sim_match.cheats` is on, which the sandbox sets. This is a match rule like the game mode, not a test branch. It keeps spawns in the command stream, so scenarios and determinism tests replay them.

Commands are checked in two places, because some rules depend on the state at the tick the command applies:

- **At the boundary,** `sim_command_check` checks what needs no state: the kind, the player number, the entity count, a target inside the map's size, and a known unit type. The UI, the scenario runner, and the command-stream parser call it, and a failure is an error there. A malformed `.cmds` file fails to load.
- **In `sim_step`,** each command is checked against the state as it applies: each handle is alive, has its current generation, and belongs to the player, and a spawn has cheats on and room in the pool. A handle that fails is skipped, and a command with no valid handle or a spawn that fails does nothing. This is a defined rule, not an error. Two spawns in one tick can race for the last slot, and under M10's 3-tick delay (§2.12) a unit can die between the order and the tick it applies. `sim_state` counts rejected commands, and the hash covers the count, so peers that disagree show up as a desync.

### Map and cost maps

The map is a grid of `uint8_t` terrain indices, `width × height`, up to 256 × 256. At load, the terrain table gives each terrain a step cost per movement class (foot, wheeled, tracked), with 0 meaning impassable. `sim_init` builds one `uint8_t` cost array per class, so pathfinding reads one array.

M2 terrains are grass, mud, road, and water. Water is impassable until bridges exist. The light tank is tracked.

### Pathfinding

A* on the tile grid, 8-connected, with no diagonal step past an impassable tile. Straight steps cost 10 and diagonal steps 14, each times the tile's cost, and the heuristic is octile distance. The open set is a binary heap in an arena scratch block. The closed set and the g-scores are arrays sized to the map, stamped with a search number so no clear is needed between searches. Ties break on f, then h, then tile index, so the result never depends on heap order. No recursion. The found path drops waypoints that lie on a straight run.

A target tile that is impassable or unreachable moves the unit to the reachable tile nearest the target, chosen by the same search.

**Group moves.** One move command for several units gives each unit its own destination: the free tiles in a spiral around the target, handed out in handle order. Units can overlap on the way, but not where they stop (open question 1).

### Movement

The unit table gives each unit type a speed in m/s, a turn rate in degrees per second, and a movement class. The loader converts them to Q16.16 tiles per tick and to binary angle per tick, at 4 m per tile (`docs/art-direction.md`) and 20 Hz. A unit turns toward its next waypoint at its turn rate. It moves only once its heading is within 1/16 of a turn of the waypoint, along the exact vector to the waypoint, and steps onto the waypoint when it is within one step. Tanks turn in place, which reads right for tracks.

### Data tables

- **`data/units.tbl`**: `[unit light_tank]` with `speed`, `turn_rate`, `movement`, `sheet` (the asset item), and the §2.9 cost and pop values, which M2 loads and checks but does not use.
- **`data/terrain.tbl`**: `[terrain NAME]` with `foot`, `wheeled`, `tracked`, and the sprite name.
- **`data/input.tbl`**: `[action camera_left]`-style bindings for the camera pan and zoom keys. M6 grows this table into the full hotkey table (§2.2).

The strict rules of §13 apply: an unknown key, a missing key, or a bad value fails the load. The hash of the tables the sim reads, `units.tbl` and `terrain.tbl`, is part of the command-stream header. `input.tbl` and `palette.tbl` don't change the sim, so they stay out of the hash, and rebinding a key never breaks a replay or the multiplayer version check.

### Snapshot and query API

`sim_snapshot` copies what the renderer and the UI need after each tick: each live entity's handle, serial, owner, unit type, position, heading, and move state. The renderer keeps the last two snapshots and interpolates between them.

The query API is a set of functions that take `const sim_state *` and return values: the entity count, an entity by serial, its tile and position, its owner, and its move state. The scenario runner and the debug tools read the game only through it.

## Files

Every new format uses the `core_tbl` format of ADR 0007 and is listed in `docs/asset-formats.md`, renamed to `docs/file-formats.md`. Each parser has a fuzz target and a seed corpus.

**Map file, `data/maps/NAME.map`.** Plain text, versioned (§8):

```
[map]
version = 1
size = 32 24

[terrain g]
name = grass

[terrain m]
name = mud

[terrain r]
name = road

[terrain w]
name = water

[rows]
r00 = ggggmmmrrrrggggg…
r01 = ggggmmmrrrrggggg…
```

One character per tile, so a map diffs line by line. Each map declares its own letters, so road and rubble (§8) never fight over `r`. The loader rejects a wrong row count, a row of the wrong length, an undeclared letter, a letter that isn't one character from `a` to `z`, a name the terrain table doesn't know, a terrain declared twice, and a size above 256. Start positions, sectors, and props wait for the editor (M12) and the economy (M7). `version` leaves room for them.

The test map, `data/maps/crossroads_small.map`, is 32 × 24: two roads that cross, a mud field, and a pond that a move order must go around.

**Command stream, `NAME.cmds`.** A header with the game version, the data-table hash, the map name, the seed, and the start time in UTC, then one section per tick that has commands. M9's replays extend this file, and M2 writes one for every E2E run.

**Determinism golden, `tests/golden/determinism/NAME.hash`.** One line per tick: the tick and its state hash in hex. Its inputs are fixtures under `tests/determinism/`: a map, unit and terrain tables, and a recorded stream. A balance change to `data/*.tbl` then never touches it.

The golden still changes whenever the hashed state gains a field, which M3 will do. The policy, accepted in ADR 0013:
- The determinism test has a `--write DIR` mode, as the tracer goldens do.
- A changed hash golden goes in the PR that changes the hashed state, an exception to the own-PR rule for golden images. The PR quotes the first tick that differed and says why the state changed, and the run-twice check and all four builds pass with the new hashes.
- The main checks never need a golden: two runs in one process match, and all four CI builds produce the same hashes. The golden is what ties the four builds together.

## Renderer

- **Projection.** A tile at `(x, y)` projects to screen `((x − y) × 32, (x + y) × 16)` at 1×. Zoom is 1×, 2×, or 3×, 2× by default (§13), set with `SDL_SetRenderScale` and nearest-neighbor textures.
- **Integer positions.** Interpolation runs in Q16.16 on the snapshot pair, with alpha from the frame clock's integer units. No float reaches a pixel position, so screenshots match on every OS. Apple Clang contracts floats by default (ADR 0008), so float interpolation could put a pixel one place off on macOS only.
- **Sheets.** `ren_sheet` loads an item manifest, its `.sheet` files, and its PNGs with `SDL_LoadPNG` into indexed surfaces. Each faction gets a texture made after swapping the faction ramp in the surface's palette (ADR 0009). The loader rejects every case `docs/asset-formats.md` lists, with the `OT_ERR_SHEET_*` errors, and fails the load on the first one.
- **Draw order.** Terrain first, in row order. Then one shadow mask for all units, blended once at 50% (`docs/asset-formats.md`). Then units, sorted by `x + y`, then by serial, so ties have a fixed order. A turret draws with its anchor on the hull's projected `turret_mount`.
- **Selection marks.** An isometric ellipse under each selected unit, in the faction color, drawn with the shadows.
- **Picking.** A click picks the topmost unit whose current sprite cell has an opaque pixel under the cursor. Pixel tests use each surface's indices, kept on the CPU. A right-click maps the screen point back to a tile with the inverse projection.

### Terrain tiles

The terrain comes from the asset pipeline, like every other sprite. `tools/assets/models/terrain.py` builds one 4 m × 4 m slab per terrain, with the existing materials, and the tracer renders it with the same camera and light. A tile needs one direction, not 32. The sheet format gains `directions = 1`, which the tracer, the gallery, and the game accept. `docs/asset-formats.md` fixes `directions = 32` today, so this changes the format. Two risks need a prototype before PR 12: the outline pass (ADR 0011) would ink every tile edge, and traced diamonds must have exact 2:1 edges to tile with no seams. Open question 2 asks for your decision after that prototype.

## Platform and the frame loop

- **The frame clock is a source.** The frame loop asks its input source for the next frame's events and the time step. The game code can't tell which source it has (§9.4).
  - The SDL source returns SDL's events and the measured time.
  - The script source returns the scenario's events and exactly one frame, so a scripted run does the same work on every machine.
- **Clock units.** Time counts in 1/1200 s, the smallest unit that divides both a 60 Hz frame (20 units) and a 20 Hz tick (60 units). The SDL source converts measured nanoseconds into these units and carries the remainder to the next frame. 1/60 s in whole nanoseconds would drift.
- **The loop** adds the time step to the accumulator, runs `sim_step` once per 60 units that have built up, at most 5 times per frame, then draws with the leftover as the interpolation alpha.
- **Arguments.** `--map NAME`, `--assets DIR`, `--data DIR`, `--scenario FILE`, `--out DIR`, and the existing `--max-frames N`.
  - Without `--map` or `--scenario`, the sandbox opens the empty window it opens today. The runs that pass only `--max-frames` keep working unchanged: the sanitizer step and `window-smoke` in `ci.yml`, `tools/lint/coverage.sh`, and `tools/gate.sh`. No workflow line or lint script changes for this.
  - `--map` and `--scenario` require `--assets` and `--data`. A missing path, or a path that doesn't load, exits non-zero.
  - `window-smoke` stays. It proves a real X11, Win32, or Cocoa window opens, which the E2E suite under the offscreen driver can't.
- **Sandbox controls.** M2's spawn control is a key that spawns a light tank at the mouse, `F5` for West and `F6` for East, bound in `data/input.tbl`. §7's spawn panel needs text, so it waits for the font (open question 3).

## E2E harness

### Scenario scripts

`tests/e2e/*.scn` follow §9.4's example:

```
load_map    crossroads_small
spawn       west light_tank 10 12
click       640 360
drag        100 100 300 300
right_click 400 220
wait_until  unit(1).tile == 20 14  timeout 400
screenshot  after_move
expect      selected == 1
```

| Command | Meaning |
|---|---|
| `load_map NAME` | Starts a match on the map, with cheats on and seed 1. |
| `spawn SIDE TYPE X Y` | Queues `SIM_CMD_SPAWN`. `unit(N)` is the Nth unit spawned, by serial. |
| `key NAME`, `click X Y`, `right_click X Y`, `double_click X Y`, `drag X1 Y1 X2 Y2` | Input events, in window pixels, through the script source. A drag spreads its motion over 4 frames. |
| `wait N` | Runs N frames. |
| `wait_until QUERY timeout N` | Runs frames until the query holds. After N frames it fails. The timeout is required. |
| `expect QUERY` | Fails unless the query holds now. |
| `screenshot NAME` | Saves `OUT/NAME.png` and compares it with `tests/e2e/golden/NAME.png`. |
| `quit` | Ends the run with exit code 0 if nothing failed. |

Queries in M2: `unit(N).tile == X Y`, `unit(N).moving`, `unit(N).idle`, `units == N`, and `selected == N`. The grammar grows with each milestone. `selected` reads the UI state, also through a `const` pointer.

The parser lives in `src/platform/scenario.c`. It rejects an unknown command, a bad argument, a `wait_until` without a timeout, and a timeout of 0, each with its own `ot_err`, and `scn_fuzz` covers it.

### A run's output

Each scenario writes to `--out`:
- its screenshots;
- every fourth frame as a PNG, which the CI job encodes into a video with `ffmpeg`;
- the command stream;
- the log, with UTC timestamps.

On failure it also writes `final.png`, prints `FILE:LINE: what failed` to stderr, and exits 1. A timeout is a failure (§9.4).

### Screenshot goldens

CI runs scenarios with `SDL_VIDEO_DRIVER=offscreen` and `SDL_RENDER_DRIVER=software`. Pixel positions are integer, sprites are indexed, and the only blend is the 50% shadow. So this note proposes an exact comparison, with no tolerance, on all three OSes, as ADR 0008 does for the tracer. §9.4 allows "a small tolerance", so exact is the stricter reading (open question 4).

SDL's software blitters have separate code paths per CPU, and the macOS runners are arm64. PR 18 proves the claim before any golden is committed: the smoke scenario's screenshot, shadow included, must match byte for byte on all three OSes in CI. If it doesn't, the PR stops and reports the difference, and the tolerance question comes back to you.

New goldens land with the scenarios that read them (M1's decision 8). A changed golden goes in its own PR, with `golden_diff`'s page extended to `tests/e2e/golden/`.

### Suites

- **Smoke**, `tests/e2e/smoke/*.scn`: start, load the map, spawn a unit, take a screenshot, quit with 0. Under a minute.
- **Gameplay**, `tests/e2e/gameplay/*.scn`: camera pan and zoom, select by click, select by box, double-click to select all of a type, move around the pond, stop, and a group move to separate tiles.

`tests/e2e/run_suite.sh SANDBOX ASSETS DATA SUITE OUT` runs every scenario of a suite in its own process. It fails if any scenario fails or is missing its goldens.

### CI

- **Packaging.** The `ship` build jobs add `data/` to the sandbox tarball, so the tested artifact holds its own tables and maps.
- **`e2e`**, a new job with a matrix of Linux, Windows, and macOS. It needs `build` and `assets`, and it never builds.
  - It downloads `sandbox-PRESET` and `assets`, and checks out only `tests/e2e/`.
  - It runs the smoke suite on every OS and the gameplay suite on Linux.
  - On Linux, it encodes each scenario's frames into a video with `ffmpeg`.
  - It uploads `e2e-OS` with the screenshots, videos, command streams, and logs.
- **Required checks.** `e2e (linux)` joins protect-main once the job merges. Windows and macOS: see open question 5.
- **The local gate** runs the smoke and gameplay suites on the `linux-clang` build, with the assets it already builds.
- **Nightly fuzzing.** `fuzz-long` runs every target in one job whose 120-minute limit "fits about three targets" (`nightly.yml`), and main already has four. M2 adds five more: map, tables, command stream, sheet, and scenario. PR 11 turns `fuzz-long` into one job per target. This is a workflow change, so it needs your label.

### Guardrail: weakened scenarios

A new rule in `tools/lint/guardrails.py`, `scenarios`, compares each `tests/e2e/**/*.scn` between base and head. It flags a scenario that:
- lowers the timeout of a `wait_until`;
- lowers its total of timeouts, which catches a wait that was deleted or reworded;
- has fewer `wait_until`, `expect`, or `screenshot` lines than before.

Deleting a scenario is already flagged, as a deleted file under `tests/` (`guardrails.py`, `tests`). The rule lands in PR 1, before the first `.scn`, with a fixture for each case above and one for a raised timeout, which passes. `.claude/rules/ci-guardrails.md` names it.

## Decisions recorded as ADRs

- **ADR 0012.** Q16.16 fixed point in tile units, binary angles and the heading frame, the sine table, exact integer square roots, and integer render positions.
- **ADR 0013.** The command stream file, the determinism fixtures, and the policy for re-recording hash goldens.
- **ADR 0014.** Plain A* and group destinations for M2, with hierarchical A*, flow fields, and steering deferred, if you accept open question 1. §13 settles pathfinding, so a deferral needs an ADR.
- **ADR 0015.** The scenario script, the frame clock as an input source, and exact screenshot goldens, if you accept open question 4.

## Planned stack

Branches are `m2/NN-name`, managed with `gh stack`. Sizes are estimates of changed lines, without generated files and goldens.

| # | Title | Scope | Size |
|---|---|---|---|
| 0 | `docs(design): M2 engine core design note` | this file | ~380 |
| 1 | `chore(guardrails): flag weakened E2E scenarios` | the `scenarios` rule, fixtures, tests, the rules file | ~200 |
| 2 | `feat(core): fixed point and the sine table` | `core_fx`, `isqrt`, the table and its generator and check, the `sim.md` rule on square roots, ADR 0012 | ~300 |
| 3 | `feat(core): PRNG, arenas, UTC time, and logging` | `core_rng`, `core_arena`, `core_time`, `core_log`, tests | ~300 |
| 4 | `refactor(core): one palette parser for the tracer and the game` | `core_palette`, the tracer moved onto it, the old copy deleted | ~250 |
| 5 | `feat(sim): entity pools, the step, and the state hash` | `sim_state`, handles, spawn and stop, `sim_hash`, tests | ~300 |
| 6 | `feat(sim): commands, snapshot, and the query API` | `sim_command_check`, the in-step rules, the rejected count, `sim_snapshot`, queries | ~300 |
| 7 | `feat(sim): map file and the terrain and unit tables` | the parsers, `data/*.tbl`, the test map, `map_fuzz`, `tables_fuzz`, error tests | ~400 |
| 8 | `feat(sim): A* pathfinding` | search, simplification, nearest reachable tile, tests | ~350 |
| 9 | `feat(sim): move orders and movement` | `SIM_CMD_MOVE`, group destinations, turning, moving, headless scenario tests, ADR 0014 | ~350 |
| 10 | `test(sim): command stream file and determinism test` | the `.cmds` parser and writer, `cmds_fuzz`, fixtures, golden hashes, ADR 0013 | ~2,200 of code in five stacked PRs, 10 to 10e |
| 11 | `chore(ci): one nightly fuzz job per target` | `nightly.yml` | ~60 |
| 12 | `feat(assets): terrain tiles` | `directions = 1`, `terrain.py`, gallery support, after the prototype | ~300 |
| 13 | `feat(render): sprite sheets and the faction palette` | `ren_sheet`, the loader errors, `sheet_fuzz` | ~350 |
| 14 | `feat(platform): frame loop, clock, and input sources` | the source interface, the SDL source, clock units, the new arguments | ~350 |
| 15 | `feat(render): isometric camera and the test map` | projection, zoom, pan, terrain drawing, `data/input.tbl` | ~350 |
| 16 | `feat(platform): scenario parser and script source` | `scenario.c`, the script source, `scn_fuzz` | ~350 |
| 17 | `feat(platform): scenario runner, queries, and screenshots` | `wait_until`, `expect`, screenshots and golden comparison, frame dumps, exit codes, ADR 0015 | ~350 |
| 18 | `test(e2e): smoke suite and the e2e job` | the smoke and camera scenarios and goldens, `run_suite.sh`, packaging, the `e2e` job, the gate | ~300 |
| 19 | `feat(render): units from the snapshot` | interpolation, depth sort, shadow mask, turret, spawn keys, a scenario | ~350 |
| 20 | `feat(ui): picking and click selection` | picking, selection state and marks, a scenario | ~300 |
| 21 | `feat(ui): box and double-click selection` | box drag, select all of a type on screen, scenarios | ~300 |
| 22 | `feat(ui): the move order` | right-click move and stop, scenarios for the pond, stop, and the group move | ~250 |
| 23 | `docs: E2E how-to` | `docs/ENGINEERING.md`, `docs/file-formats.md` | ~150 |

Order, and why:
- The guardrail rule comes first, so no scenario ever exists without it.
- The sim lands before the renderer, and each sim PR is proven headless by its own tests. The move order (9) has no UI yet, so its proof is headless scenario tests (§9.3 level 2). Its E2E scenarios come with PR 22, the PR that lets a player give the order.
- The determinism test (10) lands once every sim system of M2 exists, and its fixtures keep it out of balance changes.
- The input-source interface comes with the frame loop (14), so no UI code ever reads SDL events directly.
- The E2E harness and its CI job (16 to 18) land right after the first thing there is to see, the map. From then on, every visible PR brings its own scenario and links its CI video and screenshots, as AGENTS.md workflow item 6 requires.

**Protected paths** this stack changes, each named again in its PR:
- `tools/lint/guardrails.py`, its fixtures, and `.claude/rules/ci-guardrails.md` (PR 1);
- `.claude/rules/sim.md` and `tools/lint/py_lint.sh`, for the square-root rule and the sine-table check (PR 2);
- `CMakeLists.txt` files (PRs 2 to 17);
- `tests/fuzz/corpus/` (PRs 7, 10, 13, 16);
- `data/*.tbl` (PRs 7, 15);
- `tests/golden/determinism/` (PR 10);
- `.github/workflows/nightly.yml` (PR 11);
- `tests/e2e/golden/` (PRs 18 to 22);
- `.github/workflows/ci.yml` and `tools/gate.sh` (PR 18).

PRs 1, 2, 11, and 18 change check configs or workflow lines, so they need the `approved-exception` label. PR 4 keeps every test file, corpus folder, and test name, so it needs none.

After the stack merges, the M2 retro goes in `docs/retros/M02.md`.

## Test plan

Every error test expects its specific `ot_err`.

- **`core_fx`:** multiply and divide round to nearest, ties to even, on every input sign (ADR 0012), with an out-and-back walk that ends with no drift; the table check against `sin()`; `isqrt` on 0, 1, perfect squares, their neighbors, and `UINT64_MAX`; the direction of all 65536 headings.
- **`core_rng`:** the first outputs for a seed match PCG32's reference values.
- **`core_arena`:** alignment, and a request past the end returns `OT_ERR_NO_MEMORY`.
- **Pools:** spawn, kill, and respawn reuse an index with a new generation.
- **Commands:** an error test for each boundary rule of `sim_command_check`. For the rules in the step: a stale handle, another player's unit, and two spawns racing for the last slot each do nothing, add to the rejected count, and leave the same hash on every run.
- **Parsers** (map, unit and terrain tables, command stream, sheet and item, scenario): one error test for each rejection listed above, and a fuzz target each.
- **Pathfinding:** a straight path, a path around the pond, no corner cutting, an unreachable target ending at the nearest tile, cost maps that send tracked and foot units different ways, and a fixed result when ties happen.
- **Movement scenario tests**, headless: a tank turns in place and then drives; a group of 9 ends on 9 different tiles; a stop order holds.
- **Determinism:** the fixture stream replays to the golden hashes on all four builds, so the same file proves determinism across platforms. A second test runs the stream twice in one process and compares, with no golden.
- **Renderer:** projection and its inverse on tile corners at every zoom, and depth order with ties. These are pure functions, tested without SDL.
- **UI:** box selection and picking on a hand-made snapshot.
- **E2E:** the smoke and gameplay suites above. `run_suite.sh` has its own test that a failing, a timed-out, and a golden-less scenario each fail the suite.
- **Clock:** the SDL source's conversion carries its remainder, so 60 frames of measured time give exactly 1200 units; the script source gives 20 units a frame and 3 frames a tick.
- **Coverage.** The floor of 80% stays. `tools/lint/coverage.sh` measures `src/` and `tools/spritetracer/` together. Projection, picking, interpolation, the clock, and the scenario parser are pure functions with unit tests, and SDL calls stay in thin functions. If coverage still falls under the floor, the PR stops and asks, and the floor is not lowered (open question 7).

## Open questions

1. **Pathfinding scope.** §13 settles hierarchical A* with flow fields for groups and local steering. M2's maps are at most 32 × 24, and M2 moves one or a few tanks. This note proposes plain A* and separate destination tiles for M2, with the hierarchy, flow fields, and steering coming in M4, where the roster and larger maps need them. They would come with M3's benchmark to measure against. Recommended: defer, recorded in ADR 0014.
2. **Terrain tiles from the tracer,** with a new `directions = 1` in the sheet format. The other choice is flat colored diamonds until M11. Recommended: the tracer, so the map matches the art direction from its first frame, on one condition. Before PR 12, I prototype one tile and show you a 4 × 4 patch of it at 1× and 2×, with and without the outline, so you can judge the seams and the edges. If it doesn't tile cleanly, PR 12 draws flat diamonds and the question comes back.
3. **Spawn keys instead of §7's spawn panel** until text exists. Recommended: keys in M2. The panel comes with the font, in M3 at the latest, since M3's sandbox needs it for the tank duel.
4. **Exact screenshot goldens** instead of §9.4's "small tolerance". Recommended: exact. If an OS differs, the PR stops and reports it, as with the tracer.
5. **E2E on Windows and macOS as required checks.** §11 requires the smoke suite on all three OSes. Issue #84 made window-smoke on Windows and macOS optional because GitHub's runners stalled. Recommended: the `e2e` job runs on all three from PR 18, `e2e (linux)` becomes required at once, and Windows and macOS become required together with #84.
6. **"Open the menu"** in the smoke suite. There is no menu before M9. Recommended: M9 adds that step to the smoke suite.
7. **Coverage** of SDL-facing code. `tools/lint/coverage.sh` runs the sandbox with only `--max-frames`, and the coverage job downloads no assets, so the map and units never draw under coverage. If thin SDL wrappers still pull the total under 80%, the options are a coverage run that also builds the assets and plays the smoke suite under the offscreen driver, or an exclusion. Recommended: the smoke suite under coverage. That changes `tools/lint/coverage.sh` and the coverage job, so it needs your label when it happens.

## Decisions from review

#114 merged before the open questions were answered. You answered them in chat, and the answers are posted on #114.

1. **Pathfinding scope.** Approved: plain A* and separate destination tiles in M2, so the work that matters now moves faster. You asked that the migration not be forgotten. Issue #115 tracks hierarchical A*, flow fields, and steering for M4, and ADR 0014 will point to it.
2. **Terrain tiles.** You saw the prototype, 4 × 4 patches in four styles, and chose traced tiles with the outline off and the ground light lowered. Its measurements:
   - At direction 0, a 4 m slab projects to the exact 64 × 32 diamond, pixel for pixel.
   - The patches tile with 0 gaps and 0 overlaps.
   - With the outline on, the edges form a black grid 2 px wide.
   - At full light, ground faces up toward the sky, so it lands on the lightest shade.

   PR 12 makes three changes, and a new ADR next to ADR 0011 records them:
   - the sheet format, the tracer, the gallery, and the game accept `directions = 1`;
   - an item can turn the outline off;
   - an item can scale its ground light (the prototype used 0.62).

   A Python check keeps raised features, such as road ridges, inside the diamond.
3. **Spawn keys** until the sandbox can draw text. You weren't sure this was a question. It was a recommendation that needed only a yes, so the keys stand.
4. **Exact screenshot goldens.** You weren't sure this was a question either. It is the stricter reading of §9.4, so it stands. PR 18 proves it on all three OSes before any golden is committed.
5. **Windows and macOS stay optional for now.** Only `e2e (linux)` becomes required. Windows and macOS follow with #84.
6. **"Open the menu"** in the smoke suite waits for M9's menu. You weren't sure this was a question. It stands.
7. **Coverage.** Approved: if the floor is at risk, the coverage job plays the smoke suite, with your label.

Later design notes list only real choices as open questions. A recommendation that needs no decision goes in the body of the note.
