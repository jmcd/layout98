// usage: node tests/web.mjs build/wasm/web
// Draws every page in tests/ with the WebAssembly build, through the same code
// the web page uses, and compares the pixels with tests/*.png.
import { readFileSync, readdirSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { inflateSync } from "node:zlib";

const web = resolve(process.argv[2]);
process.chdir(new URL("..", import.meta.url).pathname);
const { loadEngine } = await import(pathToFileURL(`${web}/engine.js`));
const open = await loadEngine(name => readFileSync(`${web}/${name}`));

// 8-bit RGBA without interlacing, which is all that render writes.
function readPng(path) {
  const file = readFileSync(path), data = [];
  const width = file.readUInt32BE(16), height = file.readUInt32BE(20);
  if (file.readUInt32BE(24) !== 0x08060000) throw new Error(`${path}: not 8-bit RGBA`);
  for (let at = 8; at < file.length; at += file.readUInt32BE(at) + 12)
    if (file.toString("latin1", at + 4, at + 8) === "IDAT")
      data.push(file.subarray(at + 8, at + 8 + file.readUInt32BE(at)));
  const raw = inflateSync(Buffer.concat(data)), row = width * 4;
  const pixels = new Uint8Array(row * height);
  for (let y = 0; y < height; y++) {
    const filter = raw[y * (row + 1)];
    for (let x = 0; x < row; x++) {
      const i = y * row + x;
      const a = x >= 4 ? pixels[i - 4] : 0, b = y ? pixels[i - row] : 0;
      const c = x >= 4 && y ? pixels[i - row - 4] : 0;
      const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
      const paeth = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      pixels[i] = raw[y * (row + 1) + 1 + x] + [0, a, b, (a + b) >> 1, paeth][filter];
    }
  }
  return { width, height, pixels };
}

function compare(got, want) {
  if (got.width !== want.width || got.height !== want.height)
    return `size is ${got.width}x${got.height}, not ${want.width}x${want.height}`;
  let count = 0, first;
  for (let i = 0; i < want.pixels.length; i += 4)
    if ([0, 1, 2, 3].some(k => got.pixels[i + k] !== want.pixels[i + k])) { count++; first ??= i / 4; }
  return count && `${count} pixels differ, first at ${first % want.width},${Math.floor(first / want.width)}`;
}

const pages = readdirSync("tests").filter(name => name.endsWith(".html"));
if (!pages.length) throw new Error("no pages in tests/");
for (const name of pages) {
  const address = `file:tests/${name}`;		// as render has it: frames show theirs
  let wrong;
  try {
    const got = await open(readFileSync(`tests/${name}`), { width: 640, height: 480, address, ask: (kind, text, usual) => usual });
    wrong = compare(got, readPng(`tests/${name.replace(/html$/, "png")}`));
  } catch (error) {
    wrong = error.message;
  }
  console.log(wrong ? `FAIL tests/${name}: ${wrong}` : `ok tests/${name}`);
  if (wrong) process.exitCode = 1;
}
