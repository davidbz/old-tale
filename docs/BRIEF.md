# Old Tale: Project Brief

> A real-time tactics game inspired by Red Alert 2 and *Steel and Rubble*, written in C with an engine we build ourselves.
> Repository: https://github.com/davidbz/old-tale
> Language for all code, docs, commits, and comments: **English only**.

This brief is for an AI coding agent working through the project in milestones. Read it in full before starting. Where it says **Default**, that choice is already made. Follow it unless you raise a concrete problem in a PR. Decisions that were open questions are listed in §13. When you find a new open question, write your proposal in the milestone design note and wait for approval.

---

## 1. Vision

Two regions are at war, and nobody remembers why. The timeline is invented, but the technology and feel are World War II: riveted armor, piston engines, bolt-action rifles, propeller fighters.

The tone is **sad, grey, and worn down**, not heroic. Picture rural Europe in ruins: shelled villages, broken churches, muddy farm roads, flooded fields, leafless trees, and constant rain. The palette is desaturated, with fire and tracers as the only strong color.

The combat should feel **intense**. Every shot needs to read clearly and every hit needs weight. Destruction stays on the map.

**Factions.** Two nameless sides: **West** and **East**. No nations, flags, or lore; nobody remembers what they're fighting for. They should look different (uniforms, camo patterns, vehicle silhouettes, colors), but their stats can be mirrored at first.

**Skirmish only.** There is no campaign and no story mode, now or later. The whole game is a single match: two sides, one map, played until one side gives up. Every system serves that match. **1v1 is the main format.** Multiplayer is the target; a simple scripted bot (§2.11) exists for practice and testing.

---

## 2. Gameplay scope

### 2.1 Core roster (first pass)

| Category | Units |
|---|---|
| Infantry | Rifle squad, Engineer squad, MG team, Mortar team, Sniper, **AT team** (bazooka or AT rifle) |
| Guns (towed, crewed) | **AT gun**, **AA gun** |
| Armored vehicles | Armored car (wheeled), Half-track (carries infantry) |
| Tanks | Light tank, Medium tank, Heavy tank (at least 3 tanks with distinct roles) |
| Aircraft | Fighter (propeller) |

#### Counters

Every unit must have a clear job and a clear weakness. Tune balance against this table on purpose, and update it whenever a unit's role changes.

| Unit | Strong against | Weak against |
|---|---|---|
| Rifle squad | Capturing; other rifle squads; AT teams up close | MG teams, mortars, tanks |
| MG team | Infantry in the open (pins them down) | Mortars, snipers, flanking, armor |
| Sniper | Infantry at long range, especially MG and AT crews | Armored cars, fast flanking infantry |
| Mortar team | Dug-in or static targets: MG teams, AT guns, garrisons | Anything that closes the distance |
| AT team | Vehicles, especially from the side or rear | Infantry, MG teams |
| AT gun | Tanks at long range, even frontally | Mortars, infantry flanking it, slow to turn and relocate |
| AA gun | Aircraft | Almost everything on the ground |
| Armored car | Infantry, snipers, scouting | Every AT weapon |
| Half-track | Moving and reinforcing squads | Every AT weapon |
| Light tank | Infantry, light vehicles | AT guns, medium and heavy tanks |
| Medium tank | All-rounder | AT guns, heavy tanks, massed AT teams |
| Heavy tank | Breaking a defended line | AT guns and AT teams from the flank; its own cost, slow speed, and Fuel use |
| Fighter | Other fighters; strafing infantry and light vehicles | AA guns, enemy fighters with a better position |

#### Air combat: fighters and dogfights

Plane-vs-plane dogfights are a core feature, not an extra.

- **Planes never stop.** Fighters keep a minimum speed and a limited turn rate, so they fly turning circles instead of hovering.
- **Guns only fire forward,** in a narrow cone. Dogfights come out of that rule: getting behind an enemy plane is the whole fight. No scripted dogfight animations.
- **Simple air behaviors:** chase a target's tail; break away when hit from behind; break off and head home when low on ammo or fuel.
- **Damage:** a damaged plane trails smoke and may limp home. A plane that is shot down spirals down, the pilot bails out by parachute (visual only), and the crash leaves a burning wreck on the ground.
- **Air orders:** Air patrol over an area, Intercept, Escort a unit, Strafe (a ground-attack run along a line), Return to base.
- **What can hit aircraft:** fighters and AA guns. MG teams can fire at low passes with a small effect. Nothing else can.
- **Readability:** every aircraft casts a shadow on the ground. AA fire shows as tracers and flak bursts. One altitude layer to start with.

#### Fog of war and line of sight

Core, not optional. Each unit has a sight range. Ruins, hedgerows, forests, and smoke block line of sight, and fog reduces sight range. Players only see enemy units inside their vision. Sector ownership is the exception: it is always visible (§2.8).

### 2.2 Controls (mouse and keyboard)

- Left-click to select, drag for box select, double-click to select all units of the same type on screen.
- Right-click for the context order: move, attack, or enter.
- Shift-queue waypoints.
- Control groups: `Ctrl+1..9` to assign, `1..9` to recall, double-tap to center the camera.
- Camera: edge scroll, WASD or arrow keys, middle-mouse drag, zoom steps.
- All hotkeys come from one data table, so they can be rebound later. Never hardcode them in the logic.

### 2.3 Orders

- Move, Attack unit, **Attack-move** (attack a point and engage everything on the way), **Patrol** (between 2 or more points, engaging targets), Stop, Hold position, Guard/follow.
- Unit stances: Fire at will, Return fire, Hold fire.
- Retreat, which moves the unit to a rally point while ignoring targets.

### 2.4 Core loop

**Hold ground → earn supply → field units → hold more ground.** The opponent's will to fight is the clock.

Each system has **one simple rule** that players learn quickly, plus **one twist** that creates depth. The depth comes from how the systems connect, not from extra rules. For example, cutting one road junction lowers enemy income, slows their reinforcements, and can expose a key sector, all at once.

### 2.5 Economy: ground control and supply

- **Sectors.** Each map is split into sectors (village, crossroads, farm, church, bridge, rail yard). Each sector has one capture point, marked by a physical flag in the world.
- **Capture.** Only infantry can capture. They hold the capture point uncontested for a set time; more squads capture faster, up to a cap. Vehicles cannot capture, which keeps infantry important all game.
- **Income.** Every sector you hold adds Supply on a regular tick, and the Field HQ adds a base amount. **Supply** is the main currency.
- **Twist: supply lines.** A sector only pays if it is connected to your HQ through a chain of adjacent sectors you hold. A sector that is cut off pays nothing until it is reconnected.
- **Fuel.** A second resource, produced only by a few special sectors (fuel depot, rail yard). Only vehicles, aircraft, and their buildings cost Fuel. This gives every map 2–3 high-value objectives and makes tanks a deliberate choice.
- **Upkeep.** Each unit has a population cost. As total population grows, a rising share of income is lost to upkeep. A hard population cap still exists as a safety limit. Upkeep prevents unit spam and gives the losing side a way back into the game.
- **Implementation.** Sectors and their adjacency form one small graph in `SimState`. Income, cut-off status, capture, and the minimap overlay all read from that graph. Recompute connectivity only when a sector changes owner.

### 2.6 Production: buildings, squads, reinforcements

| Building | Produces | Requires |
|---|---|---|
| **Field HQ** (start) | Rifle squads, engineers | — |
| **Barracks** | Snipers, MG teams, mortar teams, AT teams, AT guns | Field HQ |
| **Motor pool** | Armored car, half-track, AA gun | Field HQ |
| **Tank depot** | Light and medium tanks; heavy tank after an upgrade | Motor pool |
| **Airfield** | Fighters | Motor pool |

- **Placement.** Engineers build structures inside sectors you hold and that are supplied.
- **Squads.** Infantry come in squads of 3–6 soldiers. A squad loses soldiers as it takes fire and only gets them back near the Field HQ or a half-track. That makes retreating a real decision.
- **Reinforcements arrive by road.** New units appear at the player's rear map edge on a road you hold and travel to the building's rally point. If the enemy cuts the road, they take a longer route and arrive later. This reuses the supply-line graph instead of adding a new rule.
- **Sorties.** Fighters take off, fly a mission (patrol an area or attack a target), and must return to the airfield to rearm and refuel. They cannot stay over the battlefield indefinitely.
- **Veterancy.** Three ranks with small stat gains, earned by surviving and scoring kills. Losing a veteran unit should hurt.

### 2.7 Victory: Resolve

- Each side starts with **Resolve**. When it reaches 0, that side surrenders. It fits the setting: a war nobody can explain, fought until one side can't go on.
- Resolve drops when:
  - The **enemy holds key sectors** (3–5 per map). This is the main, continuous drain.
  - **Units are lost.** Vehicles and aircraft cost more Resolve than infantry.
  - **The Field HQ is destroyed.** A large one-time hit, not an instant defeat.
- Target match length: **20–30 minutes**.
- **Annihilation** is an alternative skirmish mode: the side that loses every building and unit loses the match.

### 2.8 Minimap and control overlay

Ground control drives the economy, so the minimap is the main strategic display. It must show the **supply network**, not only where things are.

- **Minimap (corner of the HUD):**
  - Sectors filled with a faint owner color; neutral sectors are grey.
  - Thin supply-line links from held sectors back to the HQ.
  - **Cut-off sectors** shown hatched or desaturated with a "no supply" mark, readable at a glance.
  - **Contested sectors** pulse slowly and show a capture-progress ring.
  - **Key sectors** and **fuel sectors** have distinct icons.
  - Unit dots only where the player has vision. Fog of war applies to units; sector ownership is always visible to both sides.
  - Short alert pings at attacks and lost sectors.
- **Next to the minimap:** both sides' Resolve bars, and your Supply and Fuel totals with their income per minute.
- **War map (hold `Tab`):** a large overlay of the same view, adding income per sector, reinforcement entry roads, and routes that are currently blocked.
- **In the world:** a flag at each capture point that changes when the sector changes hands (on a church tower, a farm gate, a ruined wall). Holding `Alt` draws faint sector borders on the ground.
- **Interaction:** left-click the minimap to move the camera. Right-click to order the selection there (move, attack-move, and patrol waypoints all work). `Alt`+click to ping.
- **Rendering:** draw the terrain image for the minimap once per map load. Draw the sector, unit, and alert overlay each frame from the render snapshot.

### 2.9 First-pass tuning values

These are starting points to tune in playtests, not final numbers. They live in **data files** (`data/units.tbl`, `data/economy.tbl`) and are never hardcoded. The tables use per-minute and per-second values so people can read them; the loader converts them to integer per-tick values for the simulation, which keeps it deterministic.

**Economy**

| Parameter | Value |
|---|---|
| Starting Supply / Fuel | 400 / 50 |
| Field HQ base income | 60 Supply/min |
| Normal sector | 20 Supply/min |
| Key sector | 30 Supply/min |
| Fuel sector | 15 Fuel/min (+10 Supply/min) |
| Capture time, one squad | 10 s (each extra squad −25%, minimum 5 s) |
| Upkeep by population | 0–30: 0% · 31–60: 15% · 61–90: 30% · cap 100 |

**Units**

| Unit | Supply | Fuel | Pop | Build time (s) |
|---|---|---|---|---|
| Rifle squad (5) | 220 | 0 | 4 | 20 |
| Engineer squad (3) | 180 | 0 | 3 | 18 |
| MG team (3) | 260 | 0 | 3 | 22 |
| Mortar team (3) | 300 | 0 | 3 | 25 |
| Sniper (1) | 300 | 0 | 2 | 25 |
| AT team (3) | 280 | 0 | 3 | 22 |
| AT gun (crew 3) | 340 | 20 | 4 | 30 |
| AA gun (crew 3) | 300 | 20 | 3 | 28 |
| Armored car | 280 | 20 | 4 | 25 |
| Half-track | 300 | 25 | 4 | 28 |
| Light tank | 320 | 50 | 6 | 35 |
| Medium tank | 420 | 90 | 8 | 45 |
| Heavy tank | 600 | 160 | 12 | 60 |
| Fighter | 400 | 100 | 6 | 40 |

**Buildings and upgrades**

| Item | Supply | Fuel |
|---|---|---|
| Barracks | 250 | 0 |
| Motor pool | 300 | 0 |
| Tank depot | 400 | 50 |
| Airfield | 500 | 100 |
| Heavy tank upgrade | 300 | 100 |

**Resolve**

| Event | Resolve |
|---|---|
| Starting value | 500 |
| Each key sector held by the enemy | −1 every 5 s |
| Infantry squad wiped out | −10 |
| AT gun or AA gun lost | −10 |
| Armored car or half-track lost | −15 |
| Light / medium / heavy tank lost | −15 / −20 / −30 |
| Fighter lost | −15 |
| Field HQ destroyed | −150 |

### 2.10 Brainstorm: extra mechanics (propose a priority, don't build them all)

- **Armor facing.** Front, side, and rear armor values. Shots that fail to penetrate ricochet with a visible spark.
- **Suppression and morale.** Infantry under fire get pinned, crawl, and become less accurate.
- **Garrisoning.** Infantry can occupy ruined buildings.
- **Destructible terrain.** Buildings collapse in stages, bridges can be blown, and craters stay on the map.
- **Weather that affects gameplay.** Rain turns roads to mud and slows vehicles. Fog reduces sight range.
- **Crew bail-out.** Crew climb out of knocked-out tanks, and wrecks stay as cover.
- **More support units.** Howitzer, supply truck (ammo and repair in the field).
- **Engineer extras.** Mines, and blowing up or repairing bridges (which change the supply graph).
- **Smoke shells** for screening an advance.
- **Physical supply convoys.** Trucks carry fuel from depots and can be ambushed. A possible later version of fuel income.
- **More air.** Recon plane, a ground-attack plane, a bomber run as a support power, and two altitude bands (low and high).

### 2.11 Sparring bot (not a smart AI)

A simple scripted opponent. It is enough to practice against and to drive automated tests; it is not a goal to make it clever.

- **Behavior:** capture the nearest neutral sectors, defend sectors it holds, attack-move toward key sectors, retreat damaged squads, and spend its Supply and Fuel following a few fixed build orders (one infantry-heavy, one armor-heavy, one air-heavy).
- **Same rules as players:** the bot only issues commands through the same command list a human or a network peer uses. It never reads hidden state. That keeps it honest under fog of war and means bot-vs-bot matches exercise the real game code.
- **Determinism:** the bot runs inside the deterministic tick, using the seeded PRNG, so a bot-vs-bot match with the same seed always plays out the same way.
- **Bot-vs-bot in CI:** the main automated health check of the whole game (§9.5).

### 2.12 Multiplayer (1v1 first)

- **Lockstep.** Every peer runs the same deterministic simulation (§4.3) and only commands are sent over the network. A command is scheduled a few ticks in the future (default: 3 ticks, 150 ms at 20 Hz) to hide latency.
- **Desync detection.** Peers exchange a state hash every 20 ticks. On a mismatch, both peers write their state and the replay to disk, and a desync tool compares them and shows the first field that differs.
- **Connecting.** Direct IP and LAN discovery first. A relay server comes later.
- **Version check** when connecting: game version, map hash, and data-table hash must match.
- **Transport.** UDP with a small reliable, ordered channel. Default: ENet, accepted through an ADR as an exception to the single-header rule, or a small layer of our own. Decide in the M10 design note.
- **Match flow:** lobby, ready check, surrender, and a clean result screen if a player disconnects. Reconnecting to a match in progress is out of scope for the first version.
- **Testing without humans.** Two game instances on localhost with bots on both sides. This runs in CI.

### 2.13 Game shell

- **Main menu:** Skirmish, Multiplayer, Replays, Map editor, Settings, Quit.
- **Skirmish setup:** map, side, game mode (Resolve or Annihilation), and opponent (bot or human).
- **Pause** in bot matches only.
- **Settings:** resolution and window mode, UI scale, audio volumes, key rebinding, and a colorblind-safe palette option.
- **End-of-match screen with graphs over time:** Supply and Fuel income, army value, Resolve, sectors held, and losses by unit type. Built from sim snapshots, so it costs very little.
- **Replays:** recorded automatically for every match. A replay file is a header (game version, data-table hash, map, seed, start time in UTC) followed by the command stream. The replay viewer has play and pause, speeds up to 8×, seeking, a free camera, and a choice of which player's fog of war to show. Replays double as bug reports.

### 2.14 Out of scope

- **Campaign and story.** Not planned. The game is skirmish-only.
- **Reconnecting to a match in progress,** and team games larger than 2v2.
- **Audio beyond placeholder hooks** until the audio milestone (§3, Audio).

---

## 3. Visual feel: damage and firing (top priority)

Firing and damage effects matter more than any other visual feature. Every weapon and every damage state needs real care.

- **Firing.** Muzzle flash with a 1–2 frame light pop on nearby ground, recoil (barrel kick, hull rock on heavy guns), muzzle smoke that drifts with the wind, ejected casings for MGs, and dust kicked up by the blast.
- **Projectiles.** Visible tracers on MGs and cannon shells, and a short arc for indirect fire.
- **Impacts.** Different effects for dirt, mud, stone, armor (sparks or ricochet), and water. Hits leave decals: scorch marks, craters, and holes in walls.
- **Damage states for every vehicle:** pristine → damaged (scorched, bent parts) → heavily damaged (smoking, on fire) → destroyed (burning wreck, then a cold wreck that stays on the map). Optional ammo cook-off.
- **Infantry deaths.** Several death animations per unit, chosen by damage type (bullet, explosion, fire).
- **Screen feel.** Small camera shake scaled by explosion size and distance. Brief flash on large blasts.
- **Atmosphere layers.** Rain particles, puddles that ripple, wet sheen on surfaces, drifting fog, and smoke columns visible from far away.
- **Pixel-art VFX rules.** Hand-timed frame animation, not smooth alpha fades. Hot bright core that fades to dark smoke. Limited palette with dithering instead of gradients. Short, punchy timings.

### Audio

Half of the intensity comes from sound, so audio gets its own milestone.

- Use **CC0 or royalty-free** sound libraries. Record the source and license of every file in `assets/audio/LICENSES.md`.
- Our own small mixer on top of SDL3 audio: distance attenuation, left/right panning, and **voice limiting with priorities**, so fifty guns firing at once don't clip or turn to noise.
- Layered weapon sounds: a close sharp crack, plus a distant boom and echo for far-off guns and artillery.
- Ambience: rain, wind, distant shelling, and burning wrecks.
- Short UI and order-acknowledgement sounds. Voice lines can come later.

### Art direction spec

Write `docs/art-direction.md` in M1, before the first sprite is rendered, and keep every asset consistent with it. Sprites rendered weeks apart must still look like they belong together.

- **Camera:** classic 2:1 dimetric isometric angle, fixed for every sprite.
- **Lighting:** one sun direction for every asset, with soft overcast light. Shadows go on a separate layer so they are always consistent.
- **Scale:** 64×32 isometric tiles, drawn at 2× integer scale (§13). A fixed number of pixels per meter, and a size range for each class of item (infantry, vehicles, buildings, aircraft).
- **Palette:** a desaturated master palette for the world, faction accent colors, and fire, tracers, and muzzle flashes as the only saturated colors.
- **Faction colors must be colorblind-safe:** choose two colors that also differ strongly in lightness (blue and orange work better than red and green). On the minimap, use a hatch pattern as well as color. Offer an alternate palette in settings.

---

## 4. Engine architecture

### 4.1 Platform and toolchain

- **Language: C17.** Default. C23 support is still uneven across compilers.
- **Platform layer: SDL3** for window, input, audio, and GPU/2D rendering. Default. Everything else is ours.
- **Build: CMake + Ninja.** Must build on Linux (GCC and Clang), Windows (MSVC or clang-cl), and macOS (Clang).
- **Asset tooling: Python** for *offline* procedural model authoring only. The game, the engine, and the sprite ray tracer are C. No Python at runtime.
- **Third-party code:** vendored single-header libraries only (for example `stb_image_write`). Each one needs a justification in the PR.

### 4.2 Data-oriented design

- Entities are **handles** (index + generation). No entity structs with virtual-like function pointers.
- Component data is stored as **structure-of-arrays** pools. Systems are plain functions that loop over arrays.
- Memory: arenas and fixed pools allocated at startup or level load. **No `malloc` in the simulation hot path.**
- No hidden global mutable state. Pass state explicitly. The one allowed exception is the platform layer's top-level context.
- Lay data out for how it is accessed. Keep hot and cold data in separate arrays.

### 4.3 Layered, testable core

```
platform (SDL3)  →  input → commands  →  SIMULATION  →  render snapshot  →  renderer
                                          ^ pure, deterministic, headless
```

- The **simulation** is a pure step: `sim_step(SimState*, const CommandList*) → void`. It has no I/O, no wall clock, no rendering, and no SDL includes.
- **Fixed timestep:** the sim runs at a constant tick rate (default 20 Hz). Rendering interpolates between ticks.
- **Determinism:** the sim uses fixed-point math and its own seeded PRNG stored in `SimState`. Same inputs must give the same state hash on every platform and compiler. This is what makes future multiplayer and replays work, and it is also the basis of our tests.
- Rendering only reads a snapshot. It never writes back into the sim.

### 4.4 Rendering

- 2.5D isometric view built from **pre-rendered sprites**, like Red Alert 2.
- Draw order is sorted by depth. Effects are a separate layer (additive for flashes and fire, alpha for smoke).
- Animated sprites come from sprite sheets with JSON or binary metadata produced by the asset pipeline.

### 4.5 Performance targets

"Data-oriented" needs numbers to measure against:

- **300 units in a heavy fight at a steady 60 fps**, at 1080p, on a mid-range laptop (4 cores, integrated GPU).
- **One sim tick under 5 ms** in that same scenario (the budget at 20 Hz is 50 ms).
- **Maps up to 256×256 tiles.**
- **A headless bot-vs-bot match runs at least 20× real time.**
- A benchmark scenario runs in CI on every PR. Report the change in tick time and frame time in the PR; a regression of more than 10% needs a justification.

### 4.6 Debug tools

- Overlays toggled with function keys: paths, vision and line of sight, the supply graph, sector IDs, collision shapes, and an entity inspector.
- An in-game frame profiler with named scopes (each sim system, render passes), shown as bars on screen.
- Logging with levels and UTC timestamps. Logs never go to the console from inside the sim.

---

### 4.7 UI and text

- **Our own small immediate-mode UI** on the same renderer. It is used for the HUD, minimap, menus, the sandbox panels, and the map editor. No third-party UI library.
- **UI is not game logic.** UI code reads the render snapshot and emits commands into the same command list as mouse orders. It never writes into `SimState`.
- **Font:** a CC0 pixel bitmap font at the same 2× scale as the world. Record its source in the third-party notices.
- **Strings table:** the game is English only, but every player-visible string lives in `data/strings.tbl`. No text literals in UI code, so wording can change without touching code.
- **Layout scales with the integer UI scale** (1×, 2×, 3×) set in Settings.

---

## 5. Asset pipeline (no 3D software)

We use the approach from *Steel and Rubble*:

1. **Model in Python** from primitives: boxes, cylinders, ellipsoids, wedges. Each model is a small script or data file describing parts, hierarchy (hull / turret / barrel / wheels or tracks), and materials.
2. **Procedural textures:** camo patterns, rust, mud splatter, bricks, planks, damage scorch. All seeded, so builds are reproducible.
3. **A small ray tracer in C** (`tools/spritetracer/`) renders each model from **32 directions**, for every animation frame and damage state, into sprite sheets plus metadata.
4. Damage states are produced as **model variants**: parts missing, bent, scorched, or burning (emitter points exported in the metadata).
5. The pipeline is a single build target: `cmake --build . --target assets`. Output is deterministic, so a golden-image test can catch regressions.

---

## 6. Unit gallery (HTML page per item)

Every game item (unit, building, prop, effect) gets a generated HTML page that shows **all of its variations**:

- All 32 directions.
- Every animation: idle, moving, turret rotating, firing, damaged states, burning, destroyed, and death animations for infantry.
- Playback controls: play/pause, frame step, speed, direction picker, a background toggle (mud, grass, snow, checkerboard), and zoom (1×, 2×, 4× with nearest-neighbor scaling).
- An index page that links all items.

The gallery is generated by the asset pipeline. CI attaches it to every PR as an artifact and publishes the `main` version to **GitHub Pages**. A PR that adds or changes art must link to its gallery page in the description.

---

## 7. Demo build (sandbox)

A `old-tale-sandbox` executable that contains **every item added so far**:

- A spawn panel for any unit and faction, placed with the mouse.
- Toggles for rain and fog intensity, time-of-day lighting, and god mode.
- Damage tools: damage, set on fire, or destroy a selected unit.
- A slow-motion and frame-step key for judging effects.
- Economy cheats: add Supply or Fuel, set Resolve, flip a sector's owner, and show the supply graph as a debug overlay.
- A tiny test map that loads instantly.

CI builds the sandbox for Linux, Windows, and macOS on every PR and attaches it. Tagged releases publish it to GitHub Releases.

---

## 8. Map editor

- **In-engine**, as an editor mode of the same binary, so the map looks exactly as it does in game. Default.
- Features:
  - Terrain painting (mud, grass, road, water, rubble).
  - Height levels.
  - Placing props (ruined houses, church, fences, hedgerows, trees, bridges, wrecks).
  - Start positions (up to 4, so the format is ready for 2v2) and unit pre-placement.
  - **Sectors:** paint sector areas, set adjacency (with auto-suggestion from shared borders), and place capture points. Mark sectors as key or fuel sectors.
  - **Reinforcement entry roads** for each side.
  - A validation pass: every sector is reachable, each side has an entry road, and the key sectors are fair to both sides.
  - Per-map weather defaults.
  - Undo/redo.
- **The map format is versioned plain text**, so maps diff cleanly in git and PRs can review them. Include a format version and migration code.
- Later: triggers and scripted events. Leave room for them, but don't build them yet.

---

## 9. Engineering rules (strict)

### 9.1 Code style

- **Return early.** Handle errors and edge cases first, and keep the main path at the lowest indentation.
- **No `else` after a branch that returns, breaks, or continues.** In general, prefer no `else`. If an `else` is truly needed, it must be obviously clearer.
- **UTC only.** Any wall-clock time (logs, save files, replay metadata, build stamps) is UTC in ISO 8601. The simulation never reads wall-clock time; it counts ticks.
- Fixed-width integer types (`int32_t`, `uint8_t` …) in sim and data structures. `bool` from `<stdbool.h>`.
- Module prefixes on every public symbol (`sim_`, `ren_`, `ast_`, `map_` …). One header per module, and everything not public is `static`.
- Functions stay small (soft limit about 60 lines). Small enough to test and to review.
- `assert` for invariants that are programmer errors. Return codes for runtime failures. Never ignore a return code.

### 9.2 Error handling: fail fast, no best effort

When an error occurs, **return it immediately**. Do not continue with a "best effort" fallback, and do not log an error and carry on. Silent recovery causes cascading failures and hides the real cause.

- One error type for the project: `ot_err` (an enum, `OT_OK == 0`), optionally with a small context struct (where it happened and why).
- Every function that can fail returns `ot_err`, and results go through out-parameters. Mark these functions with `OT_MUST_USE` (`warn_unused_result` / `[[nodiscard]]`), so ignoring a result is a compile error.
- Check and return right away: `if (err != OT_OK) return err;`. A `cleanup:` label is the only place where resources are released on the way out.
- **Log an error once,** at the level that decides what to do about it (usually the top level of the program). Lower levels return it; they don't log it too.
- **No defaults on failure.** If a data table, sprite sheet, or map fails to load or validate, loading fails. Never fall back to a placeholder value or skip the bad entry.
- **Validate at the boundaries,** then trust the data inside. Files, network packets, and player commands are checked when they come in. Inside the simulation, a broken invariant is an `assert`, not a runtime error.
- **Network:** a malformed or unexpected packet is an error. Drop the connection; don't try to make sense of it.
- **At the top level,** a fatal error shows a clear message (in the game: an error screen; in tools: stderr) and exits with a non-zero code.
- Tests cover the error paths too: a corrupt map, a truncated replay, a bad data table, and an invalid packet each have a test that expects the specific error.
- No VLAs, no recursion in the sim, no `goto` except a single `cleanup:` label for unwinding.
- `clang-format` with a committed config. Formatting is never discussed in review.

### 9.3 Designing for tests

Think about tests **when designing**, and keep them from leaking into game logic:

- Business logic (sim) is a pure function of state + commands. Tests construct a state, apply commands, and assert on the result. You should never need a mock.
- Time, randomness, and I/O are **injected** (tick count, PRNG in state, file loaders behind an interface). Tests never need to fake a clock.
- **Never add test-only branches or flags to game logic.** If something is hard to test, change the design, not the logic.
- Test levels:
  1. **Unit tests** for math, pools, pathfinding, and damage rules.
  2. **Scenario tests**: a small headless map with scripted commands, asserting outcomes ("heavy tank frontal hit by light tank does not penetrate").
  3. **Determinism tests**: replay a recorded command stream and compare per-tick state hashes against a golden file.
  4. **Golden-image tests** for the sprite tracer.
  5. **Bot-vs-bot matches**: complete headless matches with fixed seeds. They catch crashes, asserts, desyncs, and balance drift.
  6. **End-to-end tests** against the real sandbox binary (§9.4).

### 9.4 End-to-end tests: the sandbox binary

The other test levels call the simulation directly. End-to-end tests run **the same sandbox binary that CI ships** and drive it the way a player does: mouse and keyboard in, pixels and game state out. They catch what the lower levels can't, such as input handling, camera, UI, selection, rendering, and the loading of real data files.

- **Build once, test the artifact.** The E2E job downloads the exact sandbox build from the build job and tests it. It never rebuilds.
- **Scripted input, not test branches.** The platform layer reads input through an input-source interface: one implementation for SDL, one that plays a script. The game logic has no idea which one is running (§9.3: no test-only branches).
- **Scenario scripts** in `tests/e2e/*.scn`, in plain text so they diff well:
  ```
  load_map   tests/maps/crossroads_small
  spawn      west light_tank 10 12        # sandbox cheat command
  key        F1                            # focus first unit
  drag       100 100 300 300               # box select
  right_click 400 220                      # move order
  wait_until unit(1).near 20 14  timeout 400
  screenshot after_move
  expect     sector(3).owner == west
  ```
- **Read-only query API** for `expect` and `wait_until`: unit positions, health, sector owners, resources, Resolve. Queries can't change the game.
- **Screenshots** at checkpoints are compared to golden images. CI uses SDL's offscreen video driver and the software renderer, so images are identical on every run; golden images are compared with a small tolerance.
- **Output for review:** each scenario saves its screenshots, a short video (frames encoded with `ffmpeg`), the replay file, and the log. CI attaches them to the PR, so reviewers (people or agents) can watch what happened.
- **Suites:**
  - **Smoke** (under a minute, on all three operating systems): start, open the menu, load a map, spawn a unit, quit with exit code 0.
  - **Gameplay scenarios**, one or more per feature: select and move, attack, damage states, capture a sector, cut a supply line, build and reinforce, a dogfight, win by Resolve.
  - **Multiplayer:** two binaries over loopback, scripted on both sides.
  - **Release:** the smoke suite also runs on the packaged release builds before they are published.
- **Exit codes:** 0 when every expectation passes, non-zero with the failing line and a final screenshot otherwise. A script that times out is a failure, never a skip.

### 9.5 Tooling enforced in CI (strict linting)

Zero warnings everywhere. A lint warning fails the build just like a compile error.

- Compiled with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wdouble-promotion -Wformat=2 -Wnull-dereference -Wcast-qual -Wstrict-prototypes -Wmissing-prototypes -Wvla -Wswitch-enum -Werror` (and `/W4 /WX` with MSVC).
- **`clang-tidy`** with a committed config and warnings as errors. Enable `bugprone-*`, `cert-*`, `clang-analyzer-*`, `misc-*`, `performance-*`, `portability-*`, and `readability-*`, minus a short list of exclusions, each with a written reason. Checks that enforce our own rules:
  - `readability-else-after-return` (no `else` after return).
  - `readability-function-size` and `readability-function-cognitive-complexity` (limit 15).
  - `readability-identifier-naming` (module prefixes, naming style).
  - `bugprone-unused-return-value` and `cert-err33-c` (never ignore an error).
  - `readability-braces-around-statements` (always use braces).
- **Banned functions**, checked by a lint script: `strcpy`, `strcat`, `sprintf`, `gets`, `atoi`, `atof`, `rand`/`srand` (use the sim PRNG), `time`/`localtime`/`mktime` (use the UTC time module only), and `malloc`/`free` inside `src/sim/`.
- **`cppcheck`** with all checks enabled, plus the Clang static analyzer (`analyze-build`, on our own files only; see ADR 0004).
- **`NOLINT` needs a reason** in the same comment, for example `// NOLINT(check-name): reason`. A bare `NOLINT` fails the lint step. Any *new* `NOLINT` also triggers the guardrail check (§14).
- **Fuzzing** with `libFuzzer` (plus ASan and UBSan) for every parser that reads outside input: maps, replays, data tables, scenario scripts, and network packets. Each parser gets a fuzz target in `tests/fuzz/` and a committed seed corpus. A short run (about 60 seconds per target) on every PR, and a longer run (5 minutes per target) once a week, to stay within the CI runner minutes. Every crash found becomes a regression test.
- **CI supply chain:**
  - Pin every GitHub Action to a full commit SHA, with the version in a comment.
  - Workflows default to `permissions: contents: read`; each job asks only for what it needs.
  - No secrets in PR workflows, and never use `pull_request_target`.
  - Vendored libraries (ENet, single-header libs) are pinned to an exact version, with their checksum recorded in `third_party/VERSIONS.md`.
  - Dependabot proposes updates for GitHub Actions. Updates to vendored code go through a normal PR.
- **Other languages:** Python asset tools use `ruff` and `mypy --strict`. Shell scripts use `shellcheck`. GitHub workflows use `actionlint`. `.editorconfig` applies to everything.
- AddressSanitizer and UndefinedBehaviorSanitizer test runs on Linux.
- Format check (fails if code isn't formatted).
- Tests on all three OSes.
- Asset pipeline build plus golden-image check.
- Gallery and sandbox artifacts uploaded.
- Performance benchmark (§4.5) with the change reported on the PR.
- **E2E smoke suite on every PR** (once M2 lands), and the gameplay scenarios for every feature that has one.
- **Bot-vs-bot on every PR** (once M8 lands): a few headless matches with fixed seeds, built with sanitizers. The job fails on any crash, assert, or sanitizer error. It runs each match twice, and on two operating systems, and fails if the state hashes differ. It also posts a short balance summary on the PR: win rate by side, match length, and unit mix.
- **Nightly:** a larger batch of bot-vs-bot matches (for example 200), with balance results published to GitHub Pages next to the gallery.
- **Loopback multiplayer test** (once M10 lands): two instances on localhost, bots on both sides, a full match with no desync.
- Branch protection on `main`: PR required, CI green, linear history. The agent runs as the owner's GitHub user, so there is no approval step on GitHub: **the owner's merge is the approval**, and the agent never merges.

---

## 10. Git and GitHub workflow

- Never push directly to `main`. Every change goes through a PR.
- **Stacked PRs.** Each milestone is a stack of small PRs, each building on the previous branch. Default: plain git branches, with each PR targeting the branch below it (a stacking tool like `git-spice` is fine if you set it up in M0 and document it). When a lower PR merges, rebase the stack.
- **PR size:** aim for under ~400 changed lines (excluding generated assets). Each PR does one thing and passes CI on its own.
- **Conventional Commits** (`feat(sim): …`, `fix(render): …`, `chore(ci): …`).
- **PR template:** what and why, design notes, test plan, gallery or screenshot links for visual changes, and how to try it in the sandbox.
- Generated assets: decide in M0 whether sprite sheets are committed (Git LFS) or always built in CI. Write the choice down in `docs/decisions/`.
- Architecture decisions are recorded as short ADRs in `docs/decisions/NNNN-title.md`.
- **License:** MIT for code, CC BY 4.0 for our own art and generated assets (§13). Add `LICENSE`, `LICENSE-ASSETS`, and a third-party notices file in M0.
- **Releases:** tags (`vX.Y.Z`) build release binaries for all three operating systems, and publish them to GitHub Releases. No other store or distribution site for now.

---

## 11. Roadmap

Each milestone opens with a short design note in `docs/design/` as the first PR of its stack. From M2 on, a milestone is not done until its features have E2E scenarios (§9.4) passing in CI.

| # | Milestone | Done when |
|---|---|---|
| M0 | **Bootstrap** | CMake skeleton, CI matrix, all §9.5 lint and build checks, `ot_err` error module, test harness, PR template, CODEOWNERS, `CLAUDE.md`, `AGENTS.md`, and `.claude/rules/` (already in the repo; keep them in sync), `docs/ENGINEERING.md`, guardrail check (§14), fuzz harness skeleton, pinned Actions. An empty window opens in CI-built binaries. |
| M1 | **Asset pipeline** | Python model format, C sprite tracer, 32-direction sheet + metadata, gallery generator, one light tank with all damage states visible in the gallery. |
| M2 | **Engine core** | Isometric camera, test map rendering, fixed-timestep deterministic sim, entity pools, selection, move orders with basic pathfinding, determinism test in CI. E2E harness (§9.4): scripted input source, query API, screenshot capture, and the smoke suite running on all three operating systems. |
| M3 | **Combat** | Weapons, projectiles, armor facing, damage states, death, fog of war and line of sight, the first full VFX set from §3. Sandbox shows a tank duel that feels heavy. Performance benchmark in CI. |
| M4 | **Ground roster** | All infantry, guns, vehicles, and tanks from §2.1 in sandbox and gallery. Scenario tests check the counter table. |
| M5 | **Air combat** | Fighters with forward-only guns and turning limits, dogfights, strafing, AA fire and flak, shoot-down and crash wrecks. Sandbox shows a dogfight between two groups of fighters. |
| M6 | **Orders and controls** | Attack-move, patrol, queues, stances, control groups, air orders, hotkey table. |
| M7 | **Ground control and economy** | Sector graph, capture, supply lines, Supply/Fuel income, upkeep, production buildings and queues, reinforcements by road, squads, sorties, Resolve and victory, minimap and war map (§2.4–§2.9). Scenario tests cover capture, cut-off, upkeep, and Resolve drain. A full match can be played to a win in the sandbox. |
| M8 | **Sparring bot** | §2.11 complete. Bot-vs-bot matches and their balance summary run in CI on every PR, with a nightly batch. |
| — | **Minimum playable version** | After M8: one full 1v1 match against the bot, in the sandbox, played to a win. This is the first checkpoint for judging the experiment (§15). |
| M9 | **Game shell and replays** | §2.13 complete: menus, skirmish setup, settings, key rebinding, end-of-match graphs, replay recording and viewer. |
| M10 | **Multiplayer** | §2.12 complete: 1v1 lockstep over direct IP and LAN, desync detection and tool, version check, loopback bot match in CI. |
| M11 | **Atmosphere and audio** | Rain, mud, fog, lighting, persistent decals and wrecks, and the audio section of §3. |
| M12 | **Map editor** | §8 complete, with a first real map: a ruined village in the rain. |
| M13 | **First release** | Performance pass against §4.5, two or more maps, release pipeline to GitHub Releases. |

---

## 12. How you (the agent) should work

1. Start with **M0** and nothing else. Propose the M0 stack (list of PRs) before writing code.
2. Before each milestone, write the design note: data layout, module boundaries, test plan, and any open questions.
3. Keep PRs small and stacked. Don't start a new milestone until the previous stack is merged.
4. When a rule in this brief conflicts with a practical need, don't quietly break it. Flag it in the PR and propose an ADR.
5. Every visual change must be viewable in the gallery or sandbox. If I can't see it, it isn't done.
6. Prefer boring, explicit C over clever C.
7. Every gameplay or UI feature PR adds or updates an E2E scenario and links its video from CI in the PR description.
8. Never write "best effort" error handling (§9.2). If you are tempted to continue after an error, return it and raise the question in the PR.
9. Never weaken a check to make CI pass (§14). If a test, lint rule, or golden image seems wrong, stop and explain why in the PR.
10. After each milestone, write the retro (§15).
11. Once bot-vs-bot runs in CI, any PR that changes balance or unit behavior includes the before-and-after numbers from it.

## 13. Decisions (formerly open questions)

These are settled. Follow them. If one turns out to be wrong in practice, propose a change with an ADR; don't change it quietly.

**Design (decided by the project owner)**

| Question | Decision |
|---|---|
| Faction names | **Nameless: West and East.** No nations, flags, or lore. The sides are told apart only by uniforms, camo, vehicle silhouettes, and color. |
| Sprite scale | **64×32 isometric tiles, displayed at 2× integer scale** (chunky pixels, Red Alert 2 look). Camera zoom steps are integer only (1×, 2×, 3×), with 2× the default. |
| License | **MIT for code, CC BY 4.0 for our own art and generated assets.** Third-party assets keep their own licenses, listed in a notices file. |
| 2v2 | **1v1 only for now, with a 2v2-ready map format.** Maps can hold up to 4 start positions and entry roads, and the sim does not assume exactly two players. Only 1v1 is built, tested, and balanced. |

**Technical (recommended defaults)**

| Question | Decision |
|---|---|
| Generated assets | **Built in CI, not committed.** Cache them by a hash of their inputs (model source + tracer version). Only the small golden test images are committed. No Git LFS. |
| Map editor | **Same binary**, opened from the main menu or with `--editor`. It reuses the renderer and map code directly. |
| Pathfinding | **Hierarchical A\* on the tile grid**, with a separate cost map per movement class (foot, wheeled, tracked) so mud and rain affect each one differently. Groups ordered to the same point share a flow field. Simple local steering avoids collisions. Integer math only, to stay deterministic. |
| Data tables | **Plain text, one record per line,** with named sections and `key = value` fields; for example `[unit light_tank]` followed by `cost_supply = 320`. Strict parser: an unknown key or a bad value is a load error (§9.2). **Hot reload in the sandbox only.** The hash of the loaded tables goes into replays and the multiplayer version check. |
| Network transport | **ENet**, recorded in an ADR as an exception to the single-header rule (small, C, proven, MIT). Wrapped behind our own `net_` module. |
| Command delay | **Fixed at 3 ticks (150 ms)** for the first version. Adaptive delay comes later, once real latency has been measured. |
| Capture rules | Two steps: **enemy → neutral → yours**, each at the capture time in §2.9. A capture point is contested while infantry from both sides are inside its radius, and progress freezes. If the capturers leave, progress decays at 10% per second. |
| Hidden sector ownership | **No.** Ownership is always visible. Not planned as a mode. |
| Reinforcement route when the road is cut | Reinforcements take the shortest route from **any** of your entry roads through sectors you hold or neutral ones. If no such route exists, they still arrive at your main entry road, after a 50% delay, and must fight their way in. |

## 14. Guardrails: never weaken a check

The usual way an AI-built project goes bad: a test fails, and the fix is to change the test instead of the code. These rules prevent that.

- **Protected paths** are listed in `CODEOWNERS`. The guardrail check reads that file, and PRs that touch these paths are flagged for the owner's attention before merging:
  - `.github/`, `CODEOWNERS`, `.editorconfig`, `.clang-tidy`, `.clang-format`, `.cppcheck`, `ruff.toml`, `mypy.ini`, `tools/lint/`, `tools/requirements-lint.txt`, every `CMakeLists.txt`, `CMakePresets.json`, `cmake/`.
  - `tests/golden/`, `tests/e2e/golden/`, `tests/fuzz/corpus/`.
  - `data/*.tbl` (balance values).
  - `CLAUDE.md`, `AGENTS.md`, `.claude/` (rules and settings), `docs/BRIEF.md`.
- **Locally, Claude Code is blocked** from force-pushing (other than `--force-with-lease` on its own branches), pushing to `main`, skipping hooks, admin merges, and label commands (`.claude/settings.json` deny rules). Edits to protected paths don't prompt locally, by the owner's choice. Each PR names the protected paths it changes in the PR template's "Protected paths changed" section, and the guardrail check below also flags them (from M0 PR 11). CI and branch protection are the real enforcement.
- **Golden-image updates go in their own PR,** and only there. The PR shows the old and new images side by side (CI generates an HTML diff page) and explains why the change is intended.
- **Guardrail check in CI** (`tools/lint/guardrails.py`). It fails a PR that does any of these:
  - adds a suppression: `NOLINT`, `cppcheck-suppress`, a diagnostic pragma, `noqa`, `type: ignore`, or `shellcheck disable`;
  - deletes or skips a test, a scenario, or a fuzz target, or lowers a test timeout;
  - turns a compiler warning or a sanitizer off for a target;
  - changes a check config at all, tightening included: a lint config, the warning, sanitizer, or fuzz CMake files, the presets, the lint and CI scripts, or a performance threshold file;
  - removes or edits a line of a CI workflow, or adds one that can switch a check off (`if:`, `continue-on-error:`, a path or branch filter, or a matrix `exclude:`).

  The owner chose "any change" for configs and workflows: rules that try to tell a loosening from a tightening by text had too many ways around them.

  It passes only with the **`approved-exception`** label, which only the project owner applies. The agent is denied label, merge, and review commands locally (`.claude/settings.json`), and its token has no admin rights.
- **When the agent believes a check is wrong:** stop, write the reasoning in the PR, and wait. Never work around it.

## 15. Measuring the experiment

This project is also an experiment in how well an AI agent builds a real system. Record what happens.

- **Retro after each milestone** in `docs/retros/MNN.md` (template in `docs/retros/TEMPLATE.md`): what went well, where the work drifted from the brief, rules that were violated and how they were caught (lint, CI, or review), and what should change in `AGENTS.md` or the rules.
- **Numbers per milestone,** gathered from GitHub with `gh` by a script, `tools/stats/milestone_stats.py`:
  - number of PRs, changed lines, and time from opened to merged;
  - CI runs per PR, and the CI failure rate by job (build, lint, tests, E2E, guardrails);
  - review comments per PR, and commits pushed after the first review;
  - reverted PRs, and `approved-exception` labels requested.
- **Minimum playable version** (after M8): a separate retro on the whole run so far, including whether the game *feels* right, not only whether CI is green.

