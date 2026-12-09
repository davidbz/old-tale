# 0013: The command stream file and the determinism golden

- **Status:** proposed
- **Date (UTC):** 2026-12-09
- **Source:** `docs/BRIEF.md` §2.13, §9.3, §11 (M2), §13 (Data tables), and §14, `docs/design/M02-engine-core.md` (Files and Test plan), #114

## Context

M2 is done when the simulation is deterministic and CI proves it (§11). §9.3's third test level replays a recorded command stream and compares the state hash of every tick with a golden file. §2.13 gives a replay a header: the game version, the data-table hash, the map, the seed, and the start time in UTC. §13 puts the hash of the loaded tables into replays and into the multiplayer version check. The design note left three things to this ADR: the file, the fixtures the test replays, and the rule for re-recording the golden.

## Decision

1. **One text file, `NAME.cmds`, in the table format of ADR 0007.** A `[stream]` section holds the header. A `[tick N]` section follows for each tick that has commands, in increasing order, and holds 1 to `SIM_MAX_COMMANDS` commands. Each field of a command has its own key, from `c0_player` to `c63_target`, in a fixed order. `docs/asset-formats.md` lists every key, with an example.
   - A unit is written as its handle, `INDEX:GENERATION`, not as its serial. The file then records exactly what the UI sent, stale handles included, and reading or writing it needs no `sim_state`.
   - A unit type is written by its name in the unit table.
   - The seed and the table hash are 16 lowercase hex digits, because a `uint64_t` doesn't fit the table format's integers.
2. **A strict, pure parser and writer** in `src/sim/stream.c`. Both go from buffer to buffer and allocate nothing: the caller passes every array. The parser fails at the first bad line with its own `ot_err`. It takes the map, the terrain table, and the unit table to replay on, and fails at the `tables` line with `OT_ERR_SIM_STREAM_TABLES` when the header's hash isn't theirs. It checks every command with `sim_command_check` against that match. The writer's output reads back to the same stream, and writing that stream again gives the same bytes. `cmds_fuzz` checks both properties on every input that parses.
3. **The table hash.** `sim_tables_hash` is FNV-1a 64 over the parsed values the sim reads: each terrain's name and costs, and each unit type's name, per-tick speed, per-tick turn, and movement class. The text's layout, the sheets, and the economy values the sim doesn't read stay out. A balance change that the sim reads changes the hash, and a reformatted table doesn't. A `static_assert` on the size of `sim_terrain` and `sim_unit_type` fails the build when either gains a field, until the hash covers it.
4. **Fixtures that don't depend on balance data.** `tests/determinism/` holds its own terrain and unit tables, the map `pond`, and the stream `pond_skirmish.cmds`. A change to `data/*.tbl` never changes the golden. The stream spawns units for two players and sends a group onto an island it can't reach and another into the pond, so regions and nearest tiles are exercised. It also has a STOP of a moving unit, a DESTROY of a moving unit, an order to another player's unit, a spawn that reuses a freed slot, and a stale handle. The test replays 400 ticks, so units drive, stop, and arrive.
5. **The golden,** `tests/golden/determinism/pond_skirmish.hash`. It has one line per tick from 0 to 400: the tick, a space, and `sim_hash` in 16 hex digits. Line 0 is the state that `sim_init` makes. `test_determinism` runs three checks:
   - It replays the stream and compares every line with the golden. On a mismatch, it prints the first tick that differs, with both lines.
   - It replays the stream twice in one process and compares the two runs, with no golden.
   - It checks through the query API that the unit the DESTROY at tick 80 names is still moving when the DESTROY removes it.

   When the fixture tables don't hash to the header's `tables`, reading the stream fails, and the test prints the hash the tables have. ctest runs the test on all four CI builds, so the one golden ties GCC, Clang, clang-cl, and Apple Clang together.
6. **Re-recording, a proposal for the owner.** The golden changes whenever the hashed state changes, as it will when M3 adds fields to `sim_state`.
   - The PR that changes the hashed state re-records the golden itself, with `test_determinism --write DIR`. This is a declared exception, for hash goldens only, to the rule that a changed golden goes in its own PR (`AGENTS.md`, `.claude/rules/testing.md`). That rule lets the owner compare old and new images side by side. A hash golden has no picture to compare, and a separate PR would leave the lower one failing on purpose.
   - That PR quotes the old failure, the first tick that differs with both lines, and says why the state changed.
   - The proof is that the run-twice check passes and all four CI builds pass with the new golden.
   - `tests/golden/` stays a protected path (§14), so the owner sees every change to the golden.
   - The golden is never re-recorded to make a failing test pass when the state wasn't meant to change. A golden that differs on one build means that the sim isn't deterministic, and the fix goes in the sim.

## Consequences

- One stream proves determinism across the four builds. A new system adds its commands to `pond_skirmish.cmds`, or adds a second stream next to it, in the PR that adds the system.
- A PR that changes the hashed state carries its golden, so every PR in a stack stays green.
- `sim_stream_parse` needs the map and the tables to check the commands. A caller that doesn't know them yet, such as M9's replay viewer, first reads the header alone with `sim_stream_header_parse`, then loads the map it names. The test knows its fixtures, so it loads them by path.
- `core_tbl` checks every section for duplicates against every earlier one, which ADR 0007 measured at 68 ms for 5,000 sections. M2's streams have tens of sections. A full M9 match can have thousands of ticks with commands, so M9 replaces that check, as ADR 0007 asks.
- M9's replays add their own fields to the header and raise `version`.
