"use strict";

const TICK_MS = 16;
const ZOOMS = ["1", "2", "4"];
const DEFAULT_ZOOM = "2";
const SPEEDS = ["0.25", "0.5", "1", "2", "4"];
const DEFAULT_SPEED = "1";
const SHADOW_ALPHA = 0.5;
const OPAQUE = 1;
const SHADOW_SHADE = ["grey", 0];
const MARGIN = 4;
const MARKER_RADIUS = 1;
const MARKER_SIZE = MARKER_RADIUS + 1 + MARKER_RADIUS;
const CHECKER_SIZE = 8;
const RGBA = 4;
const GREEN = 1;
const BLUE = 2;
const ALPHA = 3;
const RED_SHIFT = 16;
const GREEN_SHIFT = 8;
const BYTE = 0xff;
const HEX = 16;
const BACKGROUNDS = {
  mud: [["mud", 3]],
  grass: [["olive", 3]],
  snow: [["snow", 5]],
  checkerboard: [["grey", 2], ["grey", 5]],
};
const MARKERS = { mount: ["grey", 7], muzzle: ["fire", 7], fire: ["fire", 4], smoke: ["snow", 7] };
const ALT_SUFFIX = "_alt";
const ANIMATION_SUFFIX = "_animation";
const PATCH_SIDE = 4;
const HALF_TILE_WIDTH = 32;
const HALF_TILE_HEIGHT = 16;
const PATCH_ROW_STEP = 7;
const PATCH_COLUMN_STEP = 13;
const PATCH_CROSS_STEP = 3;

const item = JSON.parse(document.getElementById("item").textContent);
const DIRECTIONS = Object.values(item.sheets)[0].directions;
const DRAWS_SHADOWS = DIRECTIONS > 1;
const palette = item.palette;
const layers = new Map(item.layers.map((layer) => [layer.name, layer]));
const images = new Map();
const recolored = new Map();
const clocks = new Map();
const animationSelects = new Map();
const ui = {};
const grid = [];
const mask = document.createElement("canvas");
let box = null;
let lastTime = 0;

const shade = ([ramp, index]) => "#" + palette.ramps[ramp][index];
const variant = () => item.variants.find((v) => v.name === ui.variant.value);
const drawn = () => Object.keys(variant().layers);
const children = () => drawn().filter((name) => layers.get(name).parent !== null);
const animationOf = (layer) => item.animations[animationSelects.get(layer).value];
const nameOf = (layer, animation) => [item.name, variant().name, layer, animation].join(".");
const sheetName = (layer) => nameOf(layer, animationSelects.get(layer).value);
const sheetsOf = (layer) =>
  variant().layers[layer].map((animation) => item.sheets[nameOf(layer, animation)]);
const playing = () => ui.play.textContent === "Pause";
const fields = () => [
  ui.variant, ...animationSelects.values(), ui.speed, ui.direction, ui.turret,
  ui.background, ui.zoom, ui.faction, ui.shadows, ui.points,
];

function loadImage(uri) {
  return new Promise((resolve, reject) => {
    const image = new Image();
    image.onload = () => resolve(image);
    image.onerror = () => reject(new Error("can't decode an embedded PNG"));
    image.src = uri;
  });
}

function recolor(image, faction) {
  const canvas = document.createElement("canvas");
  canvas.width = image.width;
  canvas.height = image.height;
  const context = canvas.getContext("2d");
  context.drawImage(image, 0, 0);
  const pixels = context.getImageData(0, 0, canvas.width, canvas.height);
  const from = palette.factions[palette.faction].map((hex) => parseInt(hex, HEX));
  const to = palette.factions[faction].map((hex) => parseInt(hex, HEX));
  const swap = new Map(from.map((color, i) => [color, to[i]]));
  const data = pixels.data;
  for (let i = 0; i < data.length; i += RGBA) {
    const color = (data[i] << RED_SHIFT) | (data[i + GREEN] << GREEN_SHIFT) | data[i + BLUE];
    const target = swap.get(color);
    if (target === undefined || data[i + ALPHA] === 0) {
      continue;
    }
    data[i] = target >> RED_SHIFT;
    data[i + GREEN] = (target >> GREEN_SHIFT) & BYTE;
    data[i + BLUE] = target & BYTE;
  }
  context.putImageData(pixels, 0, 0);
  return canvas;
}

function colorImage(name) {
  const key = name + "/" + ui.faction.value;
  if (!recolored.has(key)) {
    recolored.set(key, recolor(images.get(name).png, ui.faction.value));
  }
  return recolored.get(key);
}

function placements(hullDirection, turretDirection) {
  const placed = new Map();
  const place = (name) => {
    if (!placed.has(name)) {
      const layer = layers.get(name);
      const at = { name, sheet: item.sheets[sheetName(name)], frame: clocks.get(name).frame };
      const parent = layer.parent === null ? null : place(layer.parent);
      const [dx, dy] = parent ? parent.sheet.points[layer.mount].offsets[parent.direction] : [0, 0];
      at.direction = parent ? turretDirection : hullDirection;
      at.x = parent ? parent.x + dx : 0;
      at.y = parent ? parent.y + dy : 0;
      placed.set(name, at);
    }
    return placed.get(name);
  };
  drawn().forEach(place);
  return [...placed.values()];
}

function positions(name) {
  const layer = layers.get(name);
  if (layer.parent === null) {
    return [[0, 0]];
  }
  const offsets = sheetsOf(layer.parent).flatMap((sheet) => sheet.points[layer.mount].offsets);
  return positions(layer.parent).flatMap(([x, y]) => offsets.map(([dx, dy]) => [x + dx, y + dy]));
}

function measure() {
  let [left, top, right, bottom] = [0, 0, 0, 0];
  const cover = (x, y, width, height) => {
    [left, top] = [Math.min(left, x), Math.min(top, y)];
    [right, bottom] = [Math.max(right, x + width), Math.max(bottom, y + height)];
  };
  for (const name of drawn()) {
    for (const sheet of sheetsOf(name)) {
      const [ax, ay] = sheet.anchor;
      const markers = Object.values(sheet.points).flatMap((point) => point.offsets);
      for (const [x, y] of positions(name)) {
        cover(x - ax, y - ay, ...sheet.cell);
        for (const [dx, dy] of markers) {
          cover(x + dx - MARKER_RADIUS, y + dy - MARKER_RADIUS, MARKER_SIZE, MARKER_SIZE);
        }
      }
    }
  }
  const x = MARGIN - left;
  const y = MARGIN - top;
  return { x, y, width: right + x + MARGIN, height: bottom + y + MARGIN };
}

function blit(context, image, p) {
  const [width, height] = p.sheet.cell;
  const [ax, ay] = p.sheet.anchor;
  const [left, top] = [p.direction * width, p.frame * height];
  const [x, y] = [box.x + p.x - ax, box.y + p.y - ay];
  context.drawImage(image, left, top, width, height, x, y, width, height);
}

function drawBackground(context) {
  const colors = BACKGROUNDS[ui.background.value].map(shade);
  for (let y = 0; y < box.height; y += CHECKER_SIZE) {
    for (let x = 0; x < box.width; x += CHECKER_SIZE) {
      context.fillStyle = colors[(x / CHECKER_SIZE + y / CHECKER_SIZE) % colors.length];
      context.fillRect(x, y, CHECKER_SIZE, CHECKER_SIZE);
    }
  }
}

function drawShadows(context, placed) {
  const shadows = mask.getContext("2d");
  shadows.clearRect(0, 0, mask.width, mask.height);
  placed.forEach((p) => blit(shadows, images.get(sheetName(p.name)).shadow, p));
  shadows.globalCompositeOperation = "source-in";
  shadows.fillStyle = shade(SHADOW_SHADE);
  shadows.fillRect(0, 0, mask.width, mask.height);
  shadows.globalCompositeOperation = "source-over";
  context.globalAlpha = SHADOW_ALPHA;
  context.drawImage(mask, 0, 0);
  context.globalAlpha = OPAQUE;
}

function drawMarkers(context, placed) {
  for (const p of placed) {
    for (const point of Object.values(p.sheet.points)) {
      const [dx, dy] = point.offsets[p.direction];
      context.fillStyle = shade(MARKERS[point.kind]);
      const [x, y] = [box.x + p.x + dx - MARKER_RADIUS, box.y + p.y + dy - MARKER_RADIUS];
      context.fillRect(x, y, MARKER_SIZE, MARKER_SIZE);
    }
  }
}

function sizeCanvas(canvas, width, height) {
  const zoom = Number(ui.zoom.value);
  canvas.width = width;
  canvas.height = height;
  canvas.style.width = width * zoom + "px";
  canvas.style.height = height * zoom + "px";
}

function drawUnit(canvas, hullDirection, turretDirection) {
  sizeCanvas(canvas, box.width, box.height);
  const context = canvas.getContext("2d");
  const placed = placements(hullDirection, turretDirection);
  drawBackground(context);
  if (DRAWS_SHADOWS && ui.shadows.checked) {
    drawShadows(context, placed);
  }
  placed.forEach((p) => blit(context, colorImage(sheetName(p.name)), p));
  if (ui.points.checked) {
    drawMarkers(context, placed);
  }
}

function patchFrame(row, column, count) {
  const scrambled = row * PATCH_ROW_STEP + column * PATCH_COLUMN_STEP;
  return (scrambled + row * column * PATCH_CROSS_STEP) % count;
}

function drawPatch(canvas) {
  const span = PATCH_SIDE - 1;
  const [width, height] = [2 * span * HALF_TILE_WIDTH, 2 * span * HALF_TILE_HEIGHT];
  sizeCanvas(canvas, box.width + width, box.height + height);
  const context = canvas.getContext("2d");
  for (let row = 0; row < PATCH_SIDE; row++) {
    for (let column = 0; column < PATCH_SIDE; column++) {
      const x = (span + row - column) * HALF_TILE_WIDTH;
      const y = (row + column) * HALF_TILE_HEIGHT;
      for (const p of placements(0, 0)) {
        const frame = patchFrame(row, column, animationOf(p.name).frame_ms.length);
        blit(context, colorImage(sheetName(p.name)), { ...p, x: p.x + x, y: p.y + y, frame });
      }
    }
  }
}

function render() {
  const hull = Number(ui.direction.value);
  const turnedBy = Number(ui.turret.value) - hull;
  const turretFor = (direction) => (direction + turnedBy + DIRECTIONS) % DIRECTIONS;
  drawUnit(ui.view, hull, turretFor(hull));
  grid.forEach((canvas, direction) => drawUnit(canvas, direction, turretFor(direction)));
  if (ui.patch !== undefined) {
    drawPatch(ui.patch);
  }
  const frames = drawn().map((layer) => {
    const count = animationOf(layer).frame_ms.length;
    return `${layer} ${animationSelects.get(layer).value} ${clocks.get(layer).frame + 1}/${count}`;
  });
  const turned = children().map((layer) => `, ${layer} ${turretFor(hull)}`).join("");
  const directions = `direction ${hull}${turned}`;
  const state = playing() ? "playing" : "paused";
  const parts = [variant().name, ...frames, directions, ui.faction.value, state];
  ui.status.textContent = parts.join(" · ");
}

function rebuild() {
  ui.animations.replaceChildren();
  animationSelects.clear();
  for (const [layer, animations] of Object.entries(variant().layers)) {
    animationSelects.set(layer, select(ui.animations, layer + ANIMATION_SUFFIX, layer, animations));
    clocks.set(layer, { frame: 0, elapsed: 0 });
  }
  box = measure();
  mask.width = box.width;
  mask.height = box.height;
  const label = ui.turret.parentElement;
  label.hidden = children().length === 0;
  label.firstChild.textContent = children().join(" and ") + " direction ";
}

function advance(elapsed) {
  let changed = false;
  let ended = false;
  for (const layer of drawn()) {
    const frameMs = animationOf(layer).frame_ms;
    const clock = clocks.get(layer);
    clock.elapsed += elapsed;
    while (clock.elapsed >= frameMs[clock.frame]) {
      const last = clock.frame === frameMs.length - 1;
      if (last && !animationOf(layer).loop) {
        clock.elapsed = 0;
        ended = true;
        break;
      }
      clock.elapsed -= frameMs[clock.frame];
      clock.frame = last ? 0 : clock.frame + 1;
      changed = true;
    }
  }
  return { changed, ended };
}

function step(by) {
  setPlaying(false);
  for (const layer of drawn()) {
    const count = animationOf(layer).frame_ms.length;
    clocks.set(layer, { frame: (clocks.get(layer).frame + by + count) % count, elapsed: 0 });
  }
  render();
}

function setPlaying(play) {
  ui.play.textContent = play ? "Pause" : "Play";
  for (const layer of drawn()) {
    const animation = animationOf(layer);
    const clock = clocks.get(layer);
    if (play && !animation.loop && clock.frame === animation.frame_ms.length - 1) {
      clocks.set(layer, { frame: 0, elapsed: 0 });
    }
  }
  render();
}

function tick() {
  const now = performance.now();
  const progress = playing() ? advance((now - lastTime) * Number(ui.speed.value)) : {};
  if (progress.ended) {
    setPlaying(false);
  }
  if (progress.changed) {
    render();
  }
  lastTime = now;
  setTimeout(tick, TICK_MS);
}

function labelled(parent, text, control) {
  parent.appendChild(document.createElement("label")).append(text + " ", control);
  return control;
}

function select(parent, id, text, values, names = values) {
  const control = document.createElement("select");
  control.id = id;
  values.forEach((value, i) => control.add(new Option(names[i], value)));
  return labelled(parent, text, control);
}

function input(parent, id, text, attributes) {
  return labelled(parent, text, Object.assign(document.createElement("input"), { id }, attributes));
}

function button(parent, text, onClick) {
  const control = parent.appendChild(document.createElement("button"));
  control.textContent = text;
  control.addEventListener("click", onClick);
  return control;
}

function saveLink() {
  const value = (c) => (c.type === "checkbox" ? String(Number(c.checked)) : c.value);
  history.replaceState(null, "", "#" + new URLSearchParams(fields().map((c) => [c.id, value(c)])));
}

function loadLink() {
  const params = new URLSearchParams(location.hash.slice(1));
  const apply = (id, value) => {
    const control = fields().find((c) => c.id === id);
    if (control === undefined) {
      throw new Error(`the link sets ${id}, which this page doesn't have`);
    }
    if (control.type === "checkbox") {
      control.checked = value === "1";
      return;
    }
    control.value = value;
    if (control.value !== value) {
      throw new Error(`the link sets ${id} to ${value}, which it can't be`);
    }
  };
  if (params.has("variant")) {
    apply("variant", params.get("variant"));
    rebuild();
  }
  params.forEach((value, id) => apply(id, value));
}

function factionName(name) {
  const side = name.replace(ALT_SUFFIX, "");
  const title = side[0].toUpperCase() + side.slice(1);
  return name.endsWith(ALT_SUFFIX) ? title + " (colorblind)" : title;
}

function buildControls(root) {
  const bar = root.appendChild(document.createElement("div"));
  bar.className = "controls";
  ui.variant = select(bar, "variant", "variant", item.variants.map((v) => v.name));
  ui.animations = bar.appendChild(document.createElement("span"));
  ui.play = button(bar, "Pause", () => setPlaying(!playing()));
  button(bar, "Previous frame", () => step(-1));
  button(bar, "Next frame", () => step(1));
  ui.speed = select(bar, "speed", "speed", SPEEDS, SPEEDS.map((s) => s + "×"));
  ui.speed.value = DEFAULT_SPEED;
  const range = { type: "range", min: 0, max: DIRECTIONS - 1, value: 0 };
  ui.direction = input(bar, "direction", "direction", range);
  ui.turret = input(bar, "turret", "turret direction", range);
  ui.background = select(bar, "background", "background", Object.keys(BACKGROUNDS));
  ui.zoom = select(bar, "zoom", "zoom", ZOOMS, ZOOMS.map((z) => z + "×"));
  ui.zoom.value = DEFAULT_ZOOM;
  const factions = Object.keys(palette.factions);
  ui.faction = select(bar, "faction", "faction", factions, factions.map(factionName));
  ui.faction.value = palette.faction;
  ui.shadows = input(bar, "shadows", "shadows", { type: "checkbox", checked: true });
  ui.shadows.parentElement.hidden = !DRAWS_SHADOWS;
  ui.points = input(bar, "points", "points", { type: "checkbox", checked: true });
  ui.status = root.appendChild(document.createElement("p"));
  ui.status.id = "status";
  ui.view = root.appendChild(document.createElement("canvas"));
  if (DIRECTIONS === 1) {
    const patch = root.appendChild(document.createElement("figure"));
    ui.patch = patch.appendChild(document.createElement("canvas"));
    patch.appendChild(document.createElement("figcaption")).textContent =
      `${PATCH_SIDE} × ${PATCH_SIDE} tiles, each frame an alternate`;
  }
  const directions = root.appendChild(document.createElement("div"));
  directions.className = "grid";
  for (let direction = 0; direction < DIRECTIONS; direction++) {
    const figure = directions.appendChild(document.createElement("figure"));
    grid.push(figure.appendChild(document.createElement("canvas")));
    figure.appendChild(document.createElement("figcaption")).textContent = `${direction}`;
    figure.addEventListener("click", () => {
      const turnedBy = Number(ui.turret.value) - Number(ui.direction.value);
      ui.turret.value = (direction + turnedBy + DIRECTIONS) % DIRECTIONS;
      ui.direction.value = direction;
      ui.direction.dispatchEvent(new Event("change", { bubbles: true }));
    });
  }
  bar.addEventListener("change", (event) => {
    if (event.target === ui.variant) {
      rebuild();
    }
    const layer = event.target.id.replace(ANIMATION_SUFFIX, "");
    if (animationSelects.get(layer) === event.target) {
      clocks.set(layer, { frame: 0, elapsed: 0 });
    }
    saveLink();
    render();
  });
  bar.addEventListener("input", render);
}

async function main() {
  for (const [name, sheet] of Object.entries(item.sheets)) {
    const [png, shadow] = await Promise.all([loadImage(sheet.png), loadImage(sheet.shadow)]);
    images.set(name, { png, shadow });
  }
  buildControls(document.getElementById("gallery"));
  rebuild();
  loadLink();
  render();
  lastTime = performance.now();
  tick();
}

main().catch((error) => {
  document.getElementById("gallery").textContent = "Error: " + error.message;
  throw error;
});
