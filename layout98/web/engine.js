// Loads the WebAssembly build of Netscape's 1998 engine and draws pages with it.
// Works in a browser and in node; `read` turns a file name into its bytes.
import createInstance from "./layout98.mjs";

const FONTS = ["Serif", "Sans", "Mono"].flatMap(family =>
  ["Regular", "Bold", "Italic", "BoldItalic"].map(style => `Liberation${family}-${style}.ttf`));

async function fetchBytes(name) {
  const reply = await fetch(new URL(name, import.meta.url));
  if (!reply.ok) throw new Error(`${name}: ${reply.status} ${reply.statusText}`);
  return new Uint8Array(await reply.arrayBuffer());
}

export async function loadEngine(read = fetchBytes) {
  const [code, ...fonts] = await Promise.all(
    [read("layout98.wasm"), ...FONTS.map(name => read(`fonts/${name}`))]);
  const compiled = await WebAssembly.compile(code);

  // The engine keeps a page's state in global variables, so every page gets a
  // fresh instance.  The compiled code and the font files are shared.
  return async function draw(html, { width, height, address = "file:page.html" }) {
    const messages = [];
    const engine = await createInstance({
      instantiateWasm(imports, done) {
        const instance = new WebAssembly.Instance(compiled, imports);
        done(instance, compiled);
        return instance.exports;
      },
      preRun: [({ FS }) => {
        FS.mkdir("/fonts");
        FONTS.forEach((name, i) => FS.createDataFile("/fonts", name, fonts[i], true, false, true));
      }],
      print: line => messages.push(line),
      printErr: line => messages.push(line),
    });
    const fail = why => { throw new Error([...messages, why].filter(Boolean).join("\n")); };

    const copy = engine._malloc(html.length || 1);
    if (!copy) fail("out of memory");
    engine.HEAPU8.set(html, copy);
    let at;
    try {
      at = engine.ccall("web_draw", "number", ["string", "number", "number", "number", "number"],
        [address, copy, html.length, width, height]);
    } catch (error) {
      fail(`the engine stopped: ${error.message ?? error}`);
    }
    if (!at) fail();
    const w = engine._web_width(), h = engine._web_height();
    return {
      width: w,
      height: h,
      pixels: new Uint8ClampedArray(engine.HEAPU8.buffer, at, w * h * 4),	// RGBA rows
      title: latin1.decode(titleBytes(engine)),
      messages,
    };
  };
}

function titleBytes(engine) {
  const start = engine._web_title();
  return engine.HEAPU8.slice(start, engine.HEAPU8.indexOf(0, start));
}

// The engine reads one byte per character: Latin-1 plus Windows' additions.
const latin1 = new TextDecoder("windows-1252");
const byteFor = new Map(Array.from({ length: 256 }, (_, i) =>
  [latin1.decode(new Uint8Array([i])), i]));

export function encode(text) {
  return Uint8Array.from(text, c => byteFor.get(c) ?? 0x3f);	// "?" for the rest
}

// Files are often UTF-8 now, which bytes that are not UTF-8 rarely imitate.
export function decode(bytes) {
  try {
    return new TextDecoder("utf-8", { fatal: true }).decode(bytes);
  } catch {
    return latin1.decode(bytes);
  }
}
