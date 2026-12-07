"use strict";

const ZOOM = 2;
const SHADOW_ALPHA = 0.5;
const OPAQUE = 1;

function loadImage(uri) {
  return new Promise((resolve, reject) => {
    const image = new Image();
    image.onload = () => resolve(image);
    image.onerror = () => reject(new Error("can't decode an embedded PNG"));
    image.src = uri;
  });
}

function playSheet(parent, name, sheet, animation, images) {
  const [png, shadow] = images;
  const height = sheet.cell[1];
  const figure = parent.appendChild(document.createElement("figure"));
  const canvas = figure.appendChild(document.createElement("canvas"));
  figure.appendChild(document.createElement("figcaption")).textContent = name;
  canvas.width = png.width;
  canvas.height = height;
  canvas.style.width = png.width * ZOOM + "px";
  canvas.style.height = height * ZOOM + "px";
  const context = canvas.getContext("2d");
  let frame = 0;
  const draw = () => {
    context.clearRect(0, 0, canvas.width, canvas.height);
    for (const [image, alpha] of [[shadow, SHADOW_ALPHA], [png, OPAQUE]]) {
      context.globalAlpha = alpha;
      context.drawImage(image, 0, frame * height, png.width, height, 0, 0, png.width, height);
    }
    const wait = animation.frame_ms[frame];
    frame = (frame + 1) % sheet.frames;
    setTimeout(draw, wait);
  };
  draw();
}

async function main() {
  const item = JSON.parse(document.getElementById("item").textContent);
  const root = document.getElementById("gallery");
  for (const variant of item.variants) {
    const section = root.appendChild(document.createElement("section"));
    section.appendChild(document.createElement("h2")).textContent = variant.name;
    for (const [layer, animations] of Object.entries(variant.layers)) {
      for (const animation of animations) {
        const name = [item.name, variant.name, layer, animation].join(".");
        const sheet = item.sheets[name];
        const images = await Promise.all([loadImage(sheet.png), loadImage(sheet.shadow)]);
        playSheet(section, name, sheet, item.animations[animation], images);
      }
    }
  }
}

main();
