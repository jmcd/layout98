// The contents of this file are subject to the Netscape Public License
// Version 1.0 (the "License"); you may not use this file except in
// compliance with the License. You may obtain a copy of the License at
// http://www.mozilla.org/NPL/
//
// Software distributed under the License is distributed on an "AS IS"
// basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the
// License for the specific language governing rights and limitations
// under the License.
//
// The Original Code is Mozilla Communicator client code, released March
// 31, 1998.
//
// The Initial Developer of the Original Code is Netscape Communications
// Corporation. Portions created by Netscape are Copyright (C) 1998
// Netscape Communications Corporation. All Rights Reserved.
//
// Contributor(s): jmcd.

// usage: node tests/web.mjs build/wasm/web
// Draws every page in tests/ with the WebAssembly build, through the same code
// the web page uses, and compares the pixels with tests/*.png.  Then again with
// linked files that come late and out of order: the page must end up the same.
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

// Animations go on once time is real, so where they are proves nothing then.
const MOVING = { "pictures.html": [110, 0, 190, 50] };
function compare(got, want, [left, top, right, bottom] = [0, 0, 0, 0]) {
  if (got.width !== want.width || got.height !== want.height)
    return `size is ${got.width}x${got.height}, not ${want.width}x${want.height}`;
  let count = 0, first;
  for (let i = 0; i < want.pixels.length; i += 4)
    if ([0, 1, 2, 3].some(k => got.pixels[i + k] !== want.pixels[i + k])) {
      const x = i / 4 % want.width, y = Math.floor(i / 4 / want.width);
      if (x >= left && x < right && y >= top && y < bottom) continue;
      count++;
      first ??= i / 4;
    }
  return count && `${count} pixels differ, first at ${first % want.width},${Math.floor(first / want.width)}`;
}

// The page with its frames on it, as render draws them.
function whole(frame) {
  const { width, height } = frame, pixels = frame.pixels.slice();
  for (const inner of frame.frames) {
    const { x, y, width: w, height: h } = inner.place, drawn = whole(inner);
    for (let row = 0; row < Math.min(h, drawn.height, height - y); row++) {
      const from = row * drawn.width * 4;
      pixels.set(drawn.pixels.subarray(from, from + Math.min(w, drawn.width, width - x) * 4), ((y + row) * width + x) * 4);
    }
  }
  return { width, height, pixels };
}

const reply = ({ address }) => {
  try {
    return { status: 200, type: "", bytes: readFileSync(decodeURIComponent(address.replace(/^file:|[?#].*/g, ""))) };
  } catch {
    return { status: 404, type: "", bytes: new Uint8Array(0) };
  }
};
const atOnce = { ready: reply };
// The later asked for, the sooner it comes.
const late = () => {
  let wait = 60;
  return { ready: () => null, fetchNow: reply,
    fetch: request => new Promise(done => setTimeout(done, wait = Math.max(0, wait - 3), reply(request))) };
};
const loaded = page => new Promise(done => {
  const more = () => { page.timers(); if (!page.loading) done(page); };
  page.onFiles = more;
  more();
});

const pages = readdirSync("tests").filter(name => name.endsWith(".html"));
if (!pages.length) throw new Error("no pages in tests/");
for (const name of pages) {
  const address = `file:tests/${name}`;
  let wrong;
  try {
    const want = readPng(`tests/${name.replace(/html$/, "png")}`);
    for (const files of [atOnce, late()]) {
      const page = await open(readFileSync(`tests/${name}`),
        { width: 640, height: 480, address, files, ask: (kind, text, usual) => usual });
      if (files === atOnce && page.loading) throw new Error("it still waits for files");
      wrong ||= files === atOnce ? compare(whole(page), want) : compare(whole(await loaded(page)), want, MOVING[name]);
    }
  } catch (error) {
    wrong = error.message;
  }
  console.log(wrong ? `FAIL tests/${name}: ${wrong}` : `ok tests/${name}`);
  if (wrong) process.exitCode = 1;
}
