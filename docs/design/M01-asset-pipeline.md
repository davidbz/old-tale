# M1: Asset pipeline

M1 is done when the gallery shows one light tank in all 32 directions, in every animation and damage state, built by CI from a Python model and our C sprite tracer (`docs/BRIEF.md` §11). This note defines the data that flows through the pipeline, the module boundaries, the tests, and the stack of PRs. The open questions at the end need your answer before code starts.

## Goal and scope

These items are in scope, from the M1 row of §11 and the sections it points to:

- `docs/art-direction.md`, written before the first sprite (§3).
- The Python model format: parts built from boxes, cylinders, ellipsoids, and wedges, with materials and damage variants (§5).
- The C sprite tracer in `tools/spritetracer/`. It renders 32 directions for every animation frame and damage state, into sprite sheets and metadata (§5).
- The `assets` build target, deterministic, with golden-image tests (§5, §9.3).
- The gallery generator: one HTML page per item, plus an index. CI attaches the gallery to every PR and publishes the `main` version to GitHub Pages (§6).
- The golden-image diff page that §14 requires for a golden-image update.
- A fuzz target for every new parser of file input (§9.5).
- One light tank: pristine, damaged, heavily damaged, and wreck, each with its animations.

These items are out of scope:

- Drawing sprites in the sandbox. The renderer arrives in M2.
- Fire, smoke, and other effects. M1 exports their emitter points, and the gallery marks them. The effects themselves come with the M3 VFX set (§3).
- East's own vehicle silhouettes and camo. They come with the roster in M4.
- E2E scenarios. The harness arrives in M2, and the gallery is not game UI.

## The pipeline

```
tools/assets/models/light_tank.py        Python, standard library only
	│ writes one text model per variant, layer, and frame
	▼
build/assets/models/light_tank/…/*.model
	│ old-tale-spritetracer, C, links SDL3 for PNG output only
	▼
build/assets/sprites/light_tank/*.png    indexed PNG sheets, color and shadow
build/assets/sprites/light_tank/*.sheet  text metadata
	│ tools/assets/gallery.py
	▼
build/assets/gallery/index.html, light_tank.html
```

`cmake --build --preset dev --target assets` runs all three steps. Python owns every decision about what to render: hierarchy, variants, animation frames, and seeds. The tracer renders exactly the model files it is given, so the logic that changes most often lives in the language that changes most easily.

## One text format for every file

§13 already settles the format of data tables: plain text, named sections, `key = value` fields, and a strict parser. M1 uses that same format for the three files the pipeline reads or writes: models, the master palette, and sprite metadata. One parser, one fuzz target, and one set of error tests then cover all of them, and M2 reuses it for `data/*.tbl` and for loading sprite metadata in the game.

§4.4 asks for "JSON or binary metadata". The table format is neither. Writing a JSON parser in C only for metadata would double the parsing code to fuzz and test, so this note proposes the table format instead (open question 1).

`core_tbl` in `src/core/` parses a text buffer into sections and fields. Each section and field is a string view into the caller's buffer, kept in a caller-provided array, so the parser allocates nothing. It rejects a line it can't read, a duplicate key in one section, a field before the first section, and a full array, each with its own `ot_err`. The consumer reads each value with a typed getter (integer, decimal, vector, color, or name), and an unknown key is the consumer's error. Decimals have at most four fraction digits and are read as an integer over 10⁴, so a value parses to the same number on every platform.

A model file looks like this:

```
[model]
version = 1
[material hull_paint]
ramp = faction
pattern = camo
pattern_ramp = mud
seed = 17
[part hull]
shape = box
size = 4.6 2.4 1.1
transform = 1 0 0 0  0 1 0 0  0 0 1 0.6
material = hull_paint
[point turret_mount]
at = 0.2 0 1.15
kind = mount
[point engine_smoke]
at = -1.8 0 1.2
kind = smoke
```

Python flattens the part hierarchy before it writes the file, so each `transform` is in model space and the tracer has no hierarchy. A point is a named position that the tracer projects in each direction: a mount for a child layer, or an emitter for fire and smoke.

## Sprite data

**Layers.** The hull and the turret are separate layers, as in Red Alert 2. The turret model has its origin at its pivot, and the hull model has a `turret_mount` point. The game draws the turret sprite with its anchor on the hull's projected mount, so any hull direction combines with any turret direction. Rendering the pair together would need 32 × 32 frames for every turret animation. The wreck has one layer, because its turret no longer turns.

**Sheets.** One sheet holds one layer of one variant in one animation. Columns are the 32 directions and rows are the frames, so a 4-frame animation is a 32 × 4 grid of equal cells. The tracer takes the model files of one sheet in frame order, sizes the cell to the largest bounds over every direction and frame, and keeps the anchor (the model origin on the ground) at the same pixel in every cell. Each color sheet has a shadow sheet with the same grid.

**Indexed color.** Every sheet is an 8-bit indexed PNG with the master palette. The palette is a set of ramps, each 8 shades from dark to light: greys, mud, olive, rust, the faction ramp, and a saturated fire ramp. Each material names a ramp, and the light at a pixel picks the shade, with a 4 × 4 ordered dither between neighboring shades. The tracer never searches for the nearest color. Sprites use one `faction` ramp, so swapping that ramp's 8 colors repaints a sprite for West, East, or the colorblind palette. The game does the swap on the SDL surface's palette, and the gallery does it in its canvas. One render serves both sides and both palettes (open question 3).

**Metadata.** A `.sheet` file gives the cell size, the anchor, the direction count, the frame count, and each point's pixel offset in each of the 32 directions, taken from the first frame.

**Alpha** is on or off. A pixel is opaque when the model covers at least half of its 4 × 4 samples, which keeps silhouettes crisp at 2× display.

## The tracer

- **Camera.** Orthographic, with the camera 30° above the ground. A ground square seen along its diagonal then projects to a 2:1 diamond. Direction 0 faces map north, and directions step clockwise by 11.25°.
- **Scale.** A tile is 4 m on a side, so 1 m is 8√2 ≈ 11.3 pixels at 1× (open question 2). A 4.6 m light tank is about 50 pixels long, and a 1.8 m soldier about 18 pixels tall.
- **Light.** One sun from the upper left of the screen, weak, plus a strong sky term for overcast light. Soft shadows come from a fixed pattern of 16 shadow rays toward an area light, with no randomness. Fire-ramp materials ignore the light.
- **Primitives.** Box, cylinder, ellipsoid, and wedge, each intersected in its part's local space. A model has at most a few dozen parts, so the tracer tests every part for every ray, with no acceleration structure.
- **Materials.** Patterns are 3D functions of the hit point in part space, so a pattern stays on its part when the part moves. M1 needs four: solid, camo, mud splatter, and scorch. Noise comes from an integer hash of the seed and a lattice cell.
- **Data layout.** Parts are structure-of-arrays with a fixed capacity in a struct the caller passes in. The tracer is a tool, so `malloc` is allowed there, but it doesn't need it.
- **PNG files** go through `SDL_SavePNG`, which writes indexed images, and SDL 3.4's `SDL_LoadPNG` reads them back into an indexed surface for M2. M1 vendors no PNG library.
- **Module.** One header, `tools/spritetracer/tracer.h`, with the prefix `tracer_`. The PR that adds the folder adds its row to `PREFIXES` in `tools/lint/prefixes.py`. The tracer follows every C rule, and its parsing goes through `core_tbl`.

### Determinism

ADR 0001 requires byte-identical assets, and §5 requires golden images. Floating-point results differ across machines in three ways: contracted multiply-adds, library functions such as `sin`, and reordered sums. The tracer avoids all three:

- The tracer target builds with `-ffp-contract=off`.
- The tracer uses only `+`, `-`, `*`, `/`, and `sqrt`, which IEEE 754 rounds exactly the same everywhere. The 32 direction sines come from half-angle formulas, starting at the exact values of 0° and 90°, so no `sin` or `cos` call is made. The camera's `sin 30°` is exactly 0.5.
- No fast-math flag, and no parallel loops.

With these rules, the golden tests compare decoded pixels exactly, with no tolerance, on all four CI builds: Linux GCC, Linux Clang, Windows clang-cl, and macOS Apple Clang. If one platform differs anyway, the PR stops and reports it. Loosening the test to a tolerance would weaken a check. ADR 0007 records these rules.

## Python model library

`tools/assets/` uses the standard library only: no NumPy or Pillow to pin or audit. It needs Python 3.12, like the other tools. Every file passes `ruff` and `mypy --strict`.

- `model.py`: `Model`, `Part`, `Material`, and `Point`, with constructors for the four primitives. `write_model()` flattens the hierarchy and prints the text format. Parts are frozen dataclasses, so a variant is a new model, never a change to the old one.
- `damage.py`: helpers that remove a part, bend it by a rotation, scorch its material, or add an emitter point. Each helper takes a seed and uses its own `random.Random(seed)`.
- `models/light_tank.py`: the tank, its animations, and its four variants.
- `models/calibration.py`: one of each primitive and a 1.8 m figure. It checks scale, light, and palette in the gallery, and it becomes the first gallery item before the tank exists.
- `build.py`: writes every model file, runs the tracer once per sheet, and runs the gallery generator.
- `tbl.py`: reads `.sheet` and palette files for the gallery.

### The light tank

| Variant | Layers | Changes from pristine |
|---|---|---|
| pristine | hull, turret | none |
| damaged | hull, turret | scorched front plate, a fender missing, another bent |
| heavily damaged | hull, turret | heavier scorch, tools and side skirt gone, smoke emitters, a fire emitter on the engine deck |
| wreck | one | turret knocked askew and fixed, hull scorched black, tracks broken, fire and smoke emitters |

| Layer | Animations |
|---|---|
| hull | `idle` (1 frame), `move` (4 frames, track links shift by a quarter of their spacing per frame) |
| turret | `idle` (1 frame), `fire` (4 frames, the barrel recoils and returns) |
| wreck | `idle` (1 frame) |

Three variants have 10 frame rows each and the wreck has 1, so the tank is 13 color sheets and 13 shadow sheets, with 992 cells in each set. Its moving, firing, and turret rotation all show in the gallery. The burning and cold wreck share one sprite, and its fire emitters tell them apart (open question 4).

## Gallery

`tools/assets/gallery.py` writes one static page per item and an index that links them all. Each page embeds its metadata as JSON and shares one `gallery.js` and one `gallery.css`. Nothing loads from the network, so the pages work from a downloaded CI artifact and from GitHub Pages alike.

Each page has the §6 controls:
- every animation of every variant,
- play and pause, frame step, and speed,
- a direction picker and a grid of all 32 directions,
- the background (mud, grass, snow, or checkerboard),
- zoom at 1×, 2×, and 4× with nearest-neighbor scaling.

It also has:
- a turret direction that turns apart from the hull,
- the faction (West or East) and the colorblind palette,
- the shadow layer on or off,
- the point markers on or off.

`gallery.js` stays one small file with no build step. §9.5 names no JavaScript linter, and this note doesn't add one (open question 5).

## Golden-image diff page

`tools/assets/golden_diff.py` compares `tests/golden/` between the base and the head of a PR. It writes a page that shows each changed image old and new, side by side, at 4× zoom, with the changed pixels marked. CI uploads the page on every PR. With no changed images, the page says so. This is the page §14 requires before any golden image changes.

## CI

- **Golden and tracer tests** run in `ctest`, so all four `build` jobs run them, and the sanitizer job runs them under ASan and UBSan.
- **`assets`**, a new job on Ubuntu 24.04. It builds the `assets` target from the `linux-clang` preset and uploads the gallery as the `gallery` artifact. It then builds the target a second time into a new folder and fails if any byte differs. After the PR merges, the job joins the required checks.
- **`pages.yml`**, a new workflow on push to `main`. It builds the assets and deploys the gallery to GitHub Pages. Only its deploy job gets `pages: write` and `id-token: write`.
- **Fuzzing.** `tests/fuzz/tbl_fuzz.c` gets a seed corpus of one model, one palette, and one sheet. `fuzz-short` and the nightly run pick it up with the other targets.
- **Cache.** ADR 0001 says CI caches assets by an input hash. A cache saves nothing while the whole build is one tank, and it is one more thing that can serve stale bytes. PR 9 measures the build time. This note proposes no cache until the build passes 2 minutes (open question 6).
- **The local gate.** `tools/gate.sh` gains the `assets` build and the asset tool tests.

## Decisions recorded as ADRs

Each ADR lands in the first PR that relies on it.

- **ADR 0007.** The tracer's float rules (above) and exact golden images on every platform.
- **ADR 0008.** Indexed sprites: ramp shading, the faction ramp swap, and separate hull and turret layers.
- **ADR 0009.** The `core_tbl` format for models, the palette, and sprite metadata, if you accept open question 1.

## Planned stack

Branches are named `m1/NN-short-name`, and `gh stack` manages them. Sizes are changed lines, estimated before any code exists, without golden PNGs. Each PR is green on its own.

| # | Title | Scope | Size |
|---|---|---|---|
| 0 | `docs(design): M1 asset pipeline design note` | this file | ~250 |
| 1 | `docs(art): art direction and the master palette` | `docs/art-direction.md`, `data/palette.tbl` | ~200 |
| 2 | `feat(core): strict text-table parser` | `core_tbl`, its error tests, the fuzz target and corpus, ADR 0009 | ~350 |
| 3 | `feat(tracer): model loader and ray intersection` | the tracer target, `tracer.h`, the model loader, the four primitives, unit tests, the `PREFIXES` row | ~400 |
| 4 | `feat(tracer): camera, light, and palette shading` | 32 directions, soft shadows, materials, ramp shading and dither, golden images of the primitives, ADR 0007 | ~400 |
| 5 | `feat(tracer): sprite sheets, shadows, and metadata` | sheet layout, PNG output, the shadow sheet, the `.sheet` writer, projected points, a golden sheet, ADR 0008 | ~300 |
| 6 | `feat(assets): Python model library and the assets target` | `model.py`, `tbl.py`, `build.py`, `calibration.py`, the `assets` target, Python tests | ~350 |
| 7 | `feat(assets): gallery pages and index` | `gallery.py`, `gallery.js`, `gallery.css`, tests | ~400 |
| 8 | `chore(ci): assets job, gallery artifact, and Pages deploy` | the `assets` job, `pages.yml`, the gate | ~150 |
| 9 | `feat(assets): light tank with move and fire animations` | `light_tank.py`, pristine variant | ~250 |
| 10 | `feat(assets): light tank damage states` | `damage.py`, three variants and their emitters | ~250 |
| 11 | `chore(tools): golden-image diff page` | `golden_diff.py`, its CI step | ~150 |

The gallery and its CI artifact land before the tank, so you can open PR 9's tank in a browser from its CI run. PRs 4 and 5 show their work as golden PNGs, which GitHub displays in the diff. Golden images change only in their own PR. Adding a new image with the test that reads it changes no existing image, so PRs 4 and 5 add theirs with their tests.

**Protected paths** this stack changes, each named again in its PR: `data/palette.tbl` (PR 1), `CMakeLists.txt` files (PRs 2, 3, 6), `tests/fuzz/corpus/` (PR 2), `tools/lint/prefixes.py` (PR 3), `tests/golden/` (PRs 4, 5), `tools/lint/py_lint.sh` for the asset tests (PR 6), and `.github/workflows/` (PRs 8, 11). PRs 3, 6, 8, and 11 change check configs or workflow lines, so they need the `approved-exception` label.

After the stack merges, the M1 retro goes in `docs/retros/M01.md` in its own PR.

## Test plan

- **`core_tbl`:** a unit test for each value type, and a test for each error that expects its `ot_err`: a bad line, a duplicate key, a field before any section, a full array, a decimal with five fraction digits. The fuzz target runs the parser and every getter.
- **The model loader:** one test per error, such as an unknown key, an unknown shape, a missing material, or a wrong version, each with its `ot_err`.
- **Ray intersection:** for each primitive, a ray that hits at a known distance and normal, a ray that misses, and a ray that grazes an edge.
- **Camera:** a ground square projects to a 2:1 diamond, direction 8 is direction 0 turned 90°, and every direction sine squared plus its cosine squared equals 1 within one ULP.
- **Golden images:** the four primitives in two directions, and one full sheet, compared pixel for pixel on all four builds.
- **Determinism:** the `assets` job builds twice and compares bytes.
- **Python:** the same model and seed write the same text twice, every variant differs from pristine in the parts the table above names, and the gallery index links every item.
- **By hand:** before PR 9 or 10 is called ready, the agent opens its gallery from the CI artifact in a browser and checks every control.

## Open questions

1. **Metadata format.** §4.4 says JSON or binary. This note proposes the §13 table format for sprite metadata and models, so one parser covers every file the game and tools read. Do you accept the change to §4.4?
2. **Scale.** A tile is 4 m on a side, about 11.3 pixels per meter at 1×. The tank is about 50 pixels long and a soldier about 18 pixels tall. A 256 × 256 map is then about 1 km across. Is that the scale you want?
3. **One render for both sides.** In M1, West and East share the tank model and differ only in the faction ramp. Each side's own silhouette and camo arrive in M4. Is that acceptable for M1?
4. **Fire in the gallery.** M1 marks the fire and smoke emitters, and the burning and cold wreck share one sprite. The flames themselves arrive with M3's VFX. Does that meet "all damage states visible"?
5. **No JavaScript linter.** `gallery.js` is one small file with no build step. Adding ESLint would add Node.js to CI. I recommend no linter for now.
6. **No asset cache yet.** ADR 0001 calls for a cache by input hash. I propose to add it only when the asset build passes 2 minutes, and to amend ADR 0001 to say so.
