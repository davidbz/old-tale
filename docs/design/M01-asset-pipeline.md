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

`cmake --build --preset dev --target assets` runs all three steps. Python owns every decision about what to render. That covers the hierarchy, the variants, the animation frames, and the seeds. The tracer renders exactly the model files it is given, so the logic that changes most often lives in the language that changes most easily.

## One text format for every file

§13 already settles the format of data tables. It is plain text with named sections, `key = value` fields, and a strict parser. M1 uses that same format for models, the master palette, and sprite metadata. One C parser, one fuzz target, and one set of error tests then cover all three, and M2 reuses that parser for `data/*.tbl` and for sprite metadata in the game. The gallery reads metadata with a small Python reader, `tbl.py`, which is just as strict and has its own error tests.

§4.4 asks for "JSON or binary metadata". The table format is neither. Writing a JSON parser in C only for metadata would double the parsing code to fuzz and test, so this note proposes the table format instead (open question 1).

`core_tbl` in `src/core/` parses a text buffer into sections and fields. Each section and field is a string view into the caller's buffer, kept in a caller-provided array, so the parser allocates nothing. It rejects a line it can't read, a duplicate section, a duplicate key in one section, a field before the first section, a NUL byte, a carriage return, and a full array, each with its own `ot_err`. Files use LF line endings only. `.gitattributes` marks `*.tbl`, `*.model`, and `*.sheet` as `text eol=lf`, so Windows checkouts keep LF. The consumer reads each value with a typed getter (integer, decimal, vector, color, or name), and an unknown key is the consumer's error. Decimals have at most four fraction digits and are read as an integer over 10⁴, so a value parses to the same number on every platform. A value too large for `int64_t` is an error.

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

Python flattens the part hierarchy before it writes the file, so each `transform` is in model space and the tracer has no hierarchy. A point is a named position that the tracer projects in each direction. Its `kind` is `mount` for a child layer, or `fire` or `smoke` for an emitter. The model loader rejects too many parts, a transform it can't invert, and a size of zero or less.

## Sprite data

**Layers.** The hull and the turret are separate layers, as in Red Alert 2. The turret model has its origin at its pivot, and the hull model has a `turret_mount` point. The turret model's `[model]` section gives `ground = -1.15`, the height of the ground below its origin, so its shadow falls on the real ground. The game draws the turret sprite with its anchor on the hull's projected mount, so any hull direction combines with any turret direction. Rendering the pair together would need 32 × 32 frames for every turret animation. The wreck has one layer, because its turret no longer turns.

**Sheets.** One sheet holds one layer of one variant in one animation. Columns are the 32 directions and rows are the frames, so a 4-frame animation is a 32 × 4 grid of equal cells. The tracer takes the model files of one sheet in frame order, sizes the cell to the largest bounds over every direction and frame, and keeps the anchor at the same pixel in every cell. The anchor is the projected model origin. For the hull that origin is on the ground, and for the turret it is the pivot. Each color sheet has a shadow sheet with the same grid.

**Indexed color.** Every sheet is an 8-bit indexed PNG with the master palette. The palette is a set of ramps, each 8 shades from dark to light: greys, mud, olive, rust, the faction ramp, and a saturated fire ramp. Each material names a ramp, and the light at a pixel picks the shade, with a 4 × 4 ordered dither between neighboring shades. The tracer never searches for the nearest color. Sprites use one `faction` ramp, so swapping that ramp's 8 colors repaints a sprite for West, East, or the colorblind palette. The game does the swap on the SDL surface's palette. The gallery swaps colors in its canvas, by exact RGB match, so the palette loader rejects a color that appears twice. The gallery embeds each sheet as a `data:` URI, because a canvas that draws a `file://` image can't read its pixels back. One render serves both sides and both palettes, which you approved for M1.

**Metadata.** A `.sheet` file gives the cell size, the anchor, the direction count, the frame count, and each point's pixel offset in each of the 32 directions, taken from the first frame.

**Alpha** is on or off. A pixel is opaque when the model covers at least half of its 4 × 4 samples, which keeps silhouettes crisp at 2× display.

## The tracer

- **Camera.** Orthographic, with the camera 30° above the ground. A ground square seen along its diagonal then projects to a 2:1 diamond. Direction 0 faces map north, and directions step clockwise by 11.25°.
- **Scale.** A tile is 4 m on a side, so 1 m is 8√2 ≈ 11.3 pixels at 1× (open question 2). A 4.6 m light tank is about 50 pixels long, and a 1.8 m soldier about 18 pixels tall.
- **Light.** One sun from the upper left of the screen, weak, plus a strong sky term for overcast light. Soft shadows come from a fixed pattern of 16 shadow rays toward an area light, with no randomness. Fire-ramp materials ignore the light.
- **Primitives.** Box, cylinder, ellipsoid, and wedge, each intersected in its part's local space. A model has at most a few dozen parts, so the tracer tests every part for every ray, with no acceleration structure.
- **Materials.** Patterns are 3D functions of the hit point in part space, so a pattern stays on its part when the part moves. M1 needs five: solid, camo, mud, rust streaks, and scorch. Noise comes from an integer hash of the seed and a lattice cell.
- **Data layout.** Parts are structure-of-arrays with a fixed capacity in a struct the caller passes in. The tracer is a tool, so `malloc` is allowed there, but it doesn't need it.
- **PNG files** go through SDL 3.4's `SDL_SavePNG`, and M2 loads them with `SDL_LoadPNG`. The SDL header doesn't promise indexed output or an indexed surface on load. A `ctest` round trip on all four builds proves it: save an indexed surface with a transparent index, load it, and check the format, the palette, and the pixels. If it fails, the fallback is `stb_image_write`, which §4.1 names (open question 7). `SDL_LoadPNG` is meant for trusted files, and the game only loads sheets that CI built.
- **Module.** One header, `tools/spritetracer/tracer.h`, with the prefix `tracer_`. The PR that adds the folder adds the prefix to `PREFIXES` in `tools/lint/prefixes.py`, to ADR 0006's table, and to the prefix list in `.claude/rules/c-style.md`. A second fuzz target, `tests/fuzz/model_fuzz.c`, runs the model loader on top of `core_tbl`. The tracer follows every C rule, and its parsing goes through `core_tbl`.

### Determinism

ADR 0001 requires byte-identical assets, and §5 requires golden images. Floating-point results differ across machines in three ways. A compiler can contract a multiply and an add into one instruction, a math library can round `sin` differently, and a compiler can reorder a sum. The tracer avoids all three:

- The tracer target builds with `-ffp-contract=off`, spelled `/clang:-ffp-contract=off` for `clang-cl` and checked with `clang-cl -###`. Apple Clang on arm64 is where contraction happens by default, so the macOS job is the real test.
- The tracer uses only `+`, `-`, `*`, `/`, `sqrt`, `floor`, and conversions between integers and doubles. IEEE 754 defines each of them exactly, so they give the same result everywhere. The 32 direction sines come from half-angle formulas, starting at the exact values of 0° and 90°, so no `sin` or `cos` call is made. The camera's `sin 30°` is exactly 0.5.
- No fast-math flag, and no parallel loops.

With these rules, the golden tests compare decoded pixels exactly, with no tolerance, on all four CI builds: Linux GCC, Linux Clang, Windows clang-cl, and macOS Apple Clang. If one platform differs anyway, the PR stops and reports it. Loosening the test to a tolerance would weaken a check. ADR 0008 records these rules.

## Python model library

`tools/assets/` uses the standard library only, so there is no NumPy or Pillow to pin or audit. It needs Python 3.12, like the other tools. The CMake option `OT_ASSETS` adds the `assets` target and is off by default, so the Windows and macOS build jobs never look for Python. With `OT_ASSETS` on, a missing Python 3.12 fails configure. The `assets` job and `tools/gate.sh` turn it on. Every file passes `ruff` and `mypy --strict`.

- `model.py`: `Model`, `Part`, `Material`, and `Point`, with constructors for the four primitives. `write_model()` flattens the hierarchy and prints the text format. Parts are frozen dataclasses, so a variant is a new model, never a change to the old one.
- `damage.py`: helpers that remove a part, bend it by a rotation, scorch its material, or add an emitter point. Each helper takes a seed and uses its own `random.Random(seed)`.
- `models/light_tank.py`: the tank, its animations, and its four variants.
- `models/calibration.py`: one of each primitive and a 1.8 m figure. It checks scale, light, and palette in the gallery, and it becomes the first gallery item before the tank exists.
- `build.py`: writes every model file, runs the tracer once per sheet, and runs the gallery generator.
- `tbl.py`: reads `.sheet` and palette files for the gallery.

### The light tank

Every variant is dirty, the pristine one included. Mud cakes the tracks and the lower hull, dust covers the upper surfaces, and rust streaks run down from bolts and hatches. Pristine means undamaged, not clean.

| Variant | Layers | Changes from pristine |
|---|---|---|
| pristine | hull, turret | none beyond the dirt above |
| damaged | hull, turret | scorched front plate, a fender missing, another bent |
| heavily damaged | hull, turret | heavier scorch, tools and side skirt gone, smoke emitters, a fire emitter on the engine deck |
| wreck | one | turret knocked askew and fixed, hull scorched black, tracks broken, fire and smoke emitters |

| Layer | Animations |
|---|---|
| hull | `idle` (1 frame), `move` (4 frames, track links shift by a quarter of their spacing per frame) |
| turret | `idle` (1 frame), `fire` (4 frames, the barrel recoils and returns) |
| wreck | `idle` (1 frame) |

Three variants have 10 frame rows each and the wreck has 1, so the tank is 13 color sheets and 13 shadow sheets, with 992 cells in each set. Its moving, firing, and turret rotation all show in the gallery. The burning and cold wreck share one sprite, and its fire emitters tell them apart. Fire and smoke effects come later, as you decided.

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

`gallery.js` stays one small file with no build step. §9.5 names no JavaScript linter, and you decided not to add one.

## Golden-image diff page

`tools/assets/golden_diff.py` compares `tests/golden/` between the base and the head of a PR. It writes a page that shows each changed image old and new, side by side, at 4× zoom, with the changed pixels marked. CI uploads the page on every PR. With no changed images, the page says so. This is the page §14 requires before any golden image changes.

## CI

- **Golden and tracer tests** run in `ctest`, so all four `build` jobs run them, and the sanitizer job runs them under ASan and UBSan. A golden test's inputs are committed files in `tests/golden/`, next to its images. No golden test runs Python, because the build runners don't all have Python 3.12 (ADR 0005).
- **`assets`**, a new job on Ubuntu 24.04, from the PR that adds the `assets` target. It builds the target from the `linux-clang` preset with `OT_ASSETS` on and uploads `build/assets/` as the `assets` artifact. It then builds the target a second time into a new folder and fails if any byte differs. After the PR merges, the job joins the required checks.
- **`pages.yml`**, a new workflow on push to `main`. It builds the assets and publishes the gallery at the root of the GitHub Pages site.
- **Gallery previews for each PR.** `gallery-preview.yml` publishes each PR's gallery at `pr/<number>/` on the same Pages site and comments the link on the PR. You review a PR's assets in the browser, with no download. The workflow follows the rules in §9.5:
  - It runs on `workflow_run` after CI finishes, in the base repository's context, never on `pull_request_target`.
  - It never checks out or runs the PR's code. It only copies the static files from the PR's `assets` artifact.
  - It runs only for PRs whose branch is in this repository, not for PRs from forks.
  - Only this job gets `contents: write` and `pull-requests: write`. No other job gets write access.
  - The site lives on a `gh-pages` branch, so `main` and each PR have their own folder. When a PR closes, its folder is removed.
- **Fuzzing.** `tbl_fuzz` and `model_fuzz` get seed corpora of models, palettes, and sheets. `fuzz-short` and the nightly run pick them up with the other targets.
- **Cache.** §13 and ADR 0001 call for a CI cache by input hash. A cache saves nothing while the whole build is one tank, and it is one more thing that can serve stale bytes. PR 12 measures the build time. This note proposes no cache until the build passes 2 minutes (open question 6). §13 is a settled decision, so the change needs a new ADR, not an edit to ADR 0001.
- **The local gate.** `tools/gate.sh` gains the `assets` build and the asset tool tests.

## Decisions recorded as ADRs

Each ADR lands in the first PR that relies on it.

- **ADR 0007.** The `core_tbl` format for models, the palette, and sprite metadata, if you accept open question 1.
- **ADR 0008.** The tracer's float rules and exact golden images on every platform.
- **ADR 0009.** Indexed sprites: ramp shading, the faction ramp swap, and separate hull and turret layers.
- **ADR 0010.** No asset cache until the asset build passes 2 minutes, if you accept open question 6.

## Planned stack

Branches are named `m1/NN-short-name`, and `gh stack` manages them. Sizes are changed lines, estimated before any code exists, without golden PNGs. Each PR is green on its own.

| # | Title | Scope | Size |
|---|---|---|---|
| 0 | `docs(design): M1 asset pipeline design note` | this file | ~280 |
| 1 | `docs(art): art direction and the master palette` | `docs/art-direction.md`, `data/palette.tbl` | ~200 |
| 2 | `chore(tools): golden-image diff page` | `golden_diff.py`, its tests, its CI step | ~200 |
| 3 | `feat(core): strict text-table parser` | `core_tbl`, its error tests, `tbl_fuzz` and its corpus, `.gitattributes`, ADR 0007 | ~350 |
| 4 | `feat(tracer): model loader and ray intersection` | the tracer target, `tracer.h`, the model loader, the four primitives, unit tests, `model_fuzz`, the prefix | ~400 |
| 5 | `feat(tracer): camera, light, and PNG output` | 32 directions, sun and sky, soft shadows, the palette loader, PNG output and its SDL round trip, ADR 0008 | ~350 |
| 6 | `feat(tracer): materials, ramp shading, and dither` | the four patterns, noise, ramp shading, dither, golden images of the primitives | ~350 |
| 7 | `feat(tracer): sprite sheets, shadows, and metadata` | sheet layout, the shadow sheet, the `.sheet` writer, projected points, a golden sheet, ADR 0009 | ~300 |
| 8 | `feat(assets): Python model library and the assets target` | `model.py`, `tbl.py`, `build.py`, `calibration.py`, `OT_ASSETS`, the `assets` job, Python tests | ~400 |
| 9 | `feat(gallery): pages and index` | `gallery.py`, a page that plays every sheet, the index, tests | ~300 |
| 10 | `feat(gallery): playback and view controls` | `gallery.js` and `gallery.css` with the rest of the §6 controls | ~300 |
| 11 | `chore(ci): gallery on GitHub Pages, for main and each PR` | `pages.yml`, `gallery-preview.yml` | ~150 |
| 12 | `feat(assets): light tank with move and fire animations` | `light_tank.py`, pristine variant | ~250 |
| 13 | `feat(assets): light tank damage states` | `damage.py`, three variants and their emitters | ~250 |

The diff page lands before the first golden image, so every golden change in M1 has its side-by-side page. The goldens come only after the shading is final (PR 6), so no later PR in the stack should have to change them. The gallery, its controls, and its CI artifact land before the tank, so you can open PR 12's tank in a browser from its CI run. PRs 6 and 7 show their work as golden PNGs, which GitHub displays in the diff.

PRs 6 and 7 add new golden images together with the tests that read them. They change no existing image. The rule that golden images change only in their own PR is yours to read, so open question 8 asks.

**Protected paths** this stack changes, each named again in its PR:
- `data/palette.tbl` (PR 1).
- `.github/workflows/` (PRs 2, 8, 11).
- `CMakeLists.txt` files (PRs 3 through 8).
- `tests/fuzz/corpus/` (PRs 3, 4).
- `tools/lint/prefixes.py` and `.claude/rules/c-style.md`, for the `tracer_` prefix (PR 4).
- `tests/golden/` (PRs 5, 6, 7).
- `tools/lint/py_lint.sh`, for the asset tests (PR 8).
- `docs/BRIEF.md` §4.4 and §13, if you accept open questions 1 and 6 (PRs 3, 12).

PRs 2, 4, 8, and 11 change check configs or workflow lines, so they need the `approved-exception` label.

After the stack merges, the M1 retro goes in `docs/retros/M01.md` in its own PR.

## Test plan

Every error test expects its specific `ot_err`.

- **`core_tbl`:**
  - a unit test for each value type;
  - an error test for a bad line, a duplicate section, a duplicate key, a field before any section, a full array, a NUL byte, a carriage return, an integer that overflows `int64_t`, and a decimal with five fraction digits;
  - a file with no newline at its end parses;
  - `tbl_fuzz` runs the parser and every getter.
- **The model loader:** error tests for an unknown key, an unknown shape, a missing material, a wrong version, too many parts, a transform it can't invert, and a size of zero or less. `model_fuzz` runs it on top of `core_tbl`.
- **The palette loader:** error tests for a ramp without 8 shades, more than 256 colors, and a color that appears twice.
- **Ray intersection:** for each primitive, a ray that hits at a known distance and normal, a ray that misses, and a ray that grazes an edge.
- **Camera:** a ground square projects to a 2:1 diamond, and direction 8 is direction 0 turned 90°. The 32 direction sines and cosines match reference constants written as hex floats, bit for bit.
- **PNG output:** the SDL round trip described above, on all four builds.
- **Tracer errors:** given a bad model, the tracer exits non-zero with the error on stderr and leaves no sheet behind (`ot_add_failing_test`).
- **Golden images:** the four primitives in two directions, and one full sheet, compared pixel for pixel on all four builds.
- **Determinism:** the `assets` job builds twice and compares bytes.
- **Python:**
  - the same model and seed write the same text twice;
  - every variant differs from pristine in the parts the table above names;
  - `build.py` stops at the first tracer failure;
  - `tbl.py` has the same error tests as `core_tbl`;
  - `golden_diff.py` reports an added, a changed, and a removed image;
  - the gallery index links every item.
- **By hand:** before PR 12 or 13 is called ready, the agent opens its gallery from the CI artifact in a browser and checks every control.

## Decisions from review

You answered the open questions on PR #45.

1. **Metadata format.** You asked what other games do. Red Alert 2 kept its sprite frames in binary SHP files and its art metadata in `art.ini`, a text file of sections and `key = value` lines, which is the same idea as the §13 format. Tools such as TexturePacker and Aseprite export JSON. Recommended: the §13 format, so the game needs one parser. Waiting for your confirmation.
2. **Scale.** Steel and Rubble doesn't publish its scale. Red Alert 2 draws a tank about one 60 × 30 cell long, which is close to this note's tank at about 50 pixels on a 64 × 32 tile. Recommended: a 4 m tile. It is one constant in the art direction. The calibration item in the gallery shows a soldier and the primitives at that scale, and you can change it until M2 builds maps on it. Waiting for your confirmation.
3. **One render for both sides in M1.** Approved.
4. **Damage states.** Approved, with a change. Every model is dirty, as above, and the damage variants are what you review. Fire and smoke effects come later.
5. **No JavaScript linter.** Approved.
6. **No asset cache yet.** Recommended: no cache until the asset build passes 2 minutes, recorded in ADR 0010. Waiting for your confirmation.
7. **PNG fallback.** `stb_image_write` is a single C file, public domain, that writes PNG images. SDL's own PNG support is built on the same stb code. Recommended: approve it as the fallback. It is used only if the SDL round trip fails. Waiting for your confirmation.
8. **New golden images** land with the tests that read them. Approved.

You also asked to review every asset from the PR or GitHub Pages. Each PR now gets its gallery at `pr/<number>/` on GitHub Pages, linked from a PR comment, and `main` keeps the published gallery at the root (PR 11).
