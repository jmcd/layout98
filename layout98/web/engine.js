// Loads the WebAssembly build of Netscape's 1998 engine and opens pages with it.
// Works in a browser and in node; `read` turns a file name into its bytes.
import createInstance from "./layout98.mjs";

const FONTS = ["Serif", "Sans", "Mono"].flatMap(family =>
  ["Regular", "Bold", "Italic", "BoldItalic"].map(style => `Liberation${family}-${style}.ttf`));

async function fetchBytes(name) {
  const reply = await fetch(new URL(name, import.meta.url));
  if (!reply.ok) throw new Error(`${name}: ${reply.status} ${reply.statusText}`);
  return new Uint8Array(await reply.arrayBuffer());
}

// A script's alert, confirm or prompt.  Returns the text typed (for the others,
// anything), or null for Cancel.
function askPerson(kind, text, usual) {
  if (kind === "prompt") return prompt(text, usual);
  if (kind === "confirm") return confirm(text) ? "" : null;
  alert(text);
  return "";
}

// Gives open(html, options), where html is bytes.  It returns a Page.
export async function loadEngine(read = fetchBytes) {
  const [code, ...fonts] = await Promise.all(
    [read("layout98.wasm"), ...FONTS.map(name => read(`fonts/${name}`))]);
  const compiled = await WebAssembly.compile(code);

  // The engine keeps a page's state in global variables, so every page gets its
  // own instance.  The compiled code and the font files are shared.
  return async function open(html, { width, height, address = "file:page.html", ask = askPerson }) {
    const messages = [];
    let module;
    const engine = await createInstance({
      instantiateWasm(imports, done) {
        const instance = new WebAssembly.Instance(compiled, imports);
        done(instance, compiled);
        return instance.exports;
      },
      preRun: [started => {
        module = started;
        const { FS } = started;
        FS.mkdir("/fonts");
        FONTS.forEach((name, i) => FS.createDataFile("/fonts", name, fonts[i], true, false, true));
        FS.mkdir("/files");	// what file controls send
        FS.chdir("/files");
      }],
      ask(...texts) {
        const answer = ask(...texts.map(at => stringAt(module, at)));
        return answer === null ? 0 : copyString(module, answer);
      },
      print: line => messages.push(line),
      printErr: line => messages.push(line),
    });
    return new Page(engine, messages, html, width, height, address);
  };
}

function stringAt({ HEAPU8 }, at) {
  return at ? latin1.decode(HEAPU8.slice(at, HEAPU8.indexOf(0, at))) : null;
}

function copyString(engine, text) {
  const bytes = encode(text.replaceAll("\0", "")), at = engine._malloc(bytes.length + 1);
  if (!at) throw new Error("out of memory");
  engine.HEAPU8.set(bytes, at);
  engine.HEAPU8[at + bytes.length] = 0;
  return at;
}

// host/host.h's FormInfo, in its order.
const FIELDS = ["x", "y", "width", "height", "type", "form", "layer", "above", "fontPx", "line",
  "advance", "submits", "first", "left", "on", "browse", "max", "bar", "wrap", "rows",
  "multiple", "options"];

// FORM_TYPE_* in include/lo_ele.h
const TYPES = { 1: "text", 2: "radio", 3: "checkbox", 5: "submit", 6: "reset", 7: "password",
  8: "button", 10: "select", 11: "list", 12: "textarea", 15: "file", 17: "readonly" };

const WANTS = { 1: "focus", 2: "blur", 3: "select" };	// FORM_FOCUS... in host/host.h
const KEYS = { down: 0, press: 1, up: 2 };

const DOWN = 0, UP = 1, MOVE = 3;	// CL_EventType

// One open page.  Drop it to close it.  Points and sizes are in pixels from the
// top left of the document; a control is named by its place in controls().
//
// Scripts run inside most of these calls, and can change anything, even replace
// the document.  So after each: look at changed(), the size and the title again;
// see if controlsVersion is another; and ask request(), go(), wanted() and
// scrollTo() what the script wants of the browser.
export class Page {
  #engine;
  #files = new Map();		// what has been chosen in file controls

  constructor(engine, messages, html, width, height, address) {
    this.#engine = engine;
    this.messages = messages;
    this.address = address;
    const copy = engine._malloc(html.length || 1);
    if (!copy) throw new Error("out of memory");
    engine.HEAPU8.set(html, copy);
    const drawn = this.#call("open", address, copy, html.length, width, height);
    engine._free(copy);
    if (!drawn) throw new Error(messages.join("\n") || "the page could not be drawn");
  }

  get width() { return this.#call("width"); }
  get height() { return this.#call("height"); }
  get title() { return this.#string(this.#call("title")); }
  // The text for the bottom of the window: a link's address, or a script's words.
  get status() { return this.#string(this.#call("status")) ?? ""; }

  // Run the timers that are due.  Returns how many ms until the next, or -1.
  timers() { return this.#call("timers"); }

  // What a script asked for, once: how far to go in the history, or 0; where to
  // scroll to, or null; { control, what } with "focus", "blur" or "select", or null.
  go() { return this.#call("go"); }
  scrollTo() {
    const at = this.#numbers(this.#call("scroll_to"), 2);
    return at && { x: at[0], y: at[1] };
  }
  wanted() {
    const control = this.#call("wanted");
    return control < 0 ? null : { control, what: WANTS[this.#call("wants")] };
  }
  scrolled(x, y) { this.#call("scrolled", Math.round(x), Math.round(y)); }	// it is there now

  // Text arguments are handed over as C strings.
  #call(name, ...args) {
    const engine = this.#engine, copies = [];
    const plain = args.map(arg => {
      if (typeof arg !== "string") return Number(arg);
      const at = copyString(engine, arg);
      copies.push(at);
      return at;
    });
    try {
      return engine[`_web_${name}`](...plain);
    } catch (error) {
      throw new Error([...this.messages, `the engine stopped: ${error.message ?? error}`].join("\n"));
    } finally {
      copies.forEach(at => engine._free(at));
    }
  }

  #string(at) { return stringAt(this.#engine, at); }

  #numbers(at, count) {
    return at ? [...this.#engine.HEAP32.subarray(at >> 2, (at >> 2) + count)] : null;
  }

  // RGBA rows.  A view of the engine's memory: use it before calling anything else.
  get pixels() {
    return new Uint8ClampedArray(this.#engine.HEAPU8.buffer, this.#call("pixels"),
      this.width * this.height * 4);
  }

  // The rectangle that differs since the last call (at first, all of it), or null.
  changed() {
    const at = this.#numbers(this.#call("changed"), 4);
    if (!at) return null;
    const [x, y, right, bottom] = at;
    return { x, y, width: right - x, height: bottom - y };
  }

  // ---- links ----

  // Each returns the address of the link under the mouse, or null.  An image
  // that submits a form is a link with the address "".
  move(x, y) { return this.#mouse(MOVE, x, y); }
  press(x, y) { return this.#mouse(DOWN, x, y); }
  release(x, y) { return this.#mouse(UP, x, y); }
  #mouse(type, x, y) {
    this.#call("mouse", type, x, y);
    return this.#string(this.#call("link"));
  }

  // Where an address is on this page: { x, y }, or null if it is another page's.
  locate(address) {
    const at = this.#numbers(this.#call("locate", address), 2);
    return at && { x: at[0], y: at[1] };
  }

  // What a link, form or script asked to load, once; or null.
  request() {
    if (!this.#call("request")) return null;
    const text = name => this.#string(this.#call(`request_${name}`));
    const body = this.#call("request_body");
    return {
      address: text("address"),
      target: text("target"),
      replaces: !!this.#call("request_replaces"),	// this page, in the history
      isForm: !!this.#call("request_is_form"),
      method: this.#call("request_method") ? "POST" : "GET",
      headers: text("headers"),
      body: this.#engine.HEAPU8.slice(body, body + this.#call("request_body_size")),
    };
  }

  // ---- form controls ----

  get controlsVersion() { return this.#call("controls_version"); }	// changes if they do

  controls() {
    return Array.from({ length: this.#call("controls") }, (_, i) => {
      const numbers = this.#numbers(this.#call("control", i), FIELDS.length);
      const control = Object.fromEntries(FIELDS.map((name, k) => [name, numbers[k]]));
      control.type = TYPES[control.type] ?? "other";
      control.name = this.#string(this.#call("name", i));
      control.text = this.#string(this.#call("text", i));
      control.options = Array.from({ length: control.options }, (_, k) => ({
        text: this.#string(this.#call("option", i, k)),
        on: !!this.#call("option_on"),
      }));
      return control;
    });
  }

  // These only change what is there.
  type(i, text) { this.#call("type", i, text); }
  toggle(i, on) { this.#call("toggle", i, on); }
  choose(i, option, on) { this.#call("choose", i, option, on); }
  scroll(i, line, column) { this.#call("scroll", i, line, column); }
  hold(i, on) { this.#call("press", i, on); }		// draw a button pushed in
  // These also tell scripts.  onChange hears of typing at blur or submit.
  chosen(i) { this.#call("chosen", i); }		// after choose
  focus(i) { this.#call("focus", i); }
  blur(i) { this.#call("blur", i); }
  selected(i) { this.#call("select", i); }		// some of the text
  // A key goes "down", "press"es and comes "up".  which is its character's code
  // and modifiers adds 1 for Alt, 2 for Control, 4 for Shift and 8 for Meta.
  // Give -1 for a key pressed outside the controls.  Returns false to ignore it.
  key(i, way, which, modifiers = 0) { return !!this.#call("key", i, KEYS[way], which, modifiers); }
  click(i) { this.#call("click", i); }			// a button, checkbox or radio button
  submit(i) { this.#call("submit", i); }		// Return in a text field

  // Choose a file, whose bytes a multipart form then sends.
  attach(i, name, bytes) {
    name = name.replace(/[^ -.0-~]/g, "_");
    this.#engine.FS.writeFile(`/files/${name}`, bytes);
    this.#files.set(name, bytes);
    this.type(i, name);
    this.chosen(i);
  }

  // What has been filled in, for another Page of the same document.
  filled() {
    return { files: this.#files, controls: this.controls() };
  }

  fill({ files, controls }) {
    for (const [name, bytes] of files) {
      this.#engine.FS.writeFile(`/files/${name}`, bytes);
      this.#files.set(name, bytes);
    }
    const now = this.controls();
    controls.forEach((was, i) => {
      const is = now[i];
      if (is?.type !== was.type || is.name !== was.name) return;	// the source was edited
      if (is.text !== was.text && TEXT.has(is.type)) this.type(i, was.text);
      if (is.on !== was.on) this.toggle(i, was.on);
      if (is.options.length === was.options.length)
        was.options.forEach(({ on }, k) => { if (on !== is.options[k].on) this.choose(i, k, on); });
      if (was.first || was.left) this.scroll(i, was.first, was.left);
    });
    this.#call("filled");
  }
}

const TEXT = new Set(["text", "password", "file", "textarea"]);

// The engine reads one byte per character: Latin-1 plus Windows' additions.
const latin1 = new TextDecoder("windows-1252");
const byteFor = new Map(Array.from({ length: 256 }, (_, i) =>
  [latin1.decode(new Uint8Array([i])), i]));

// What the engine makes of a text.
export const throughEngine = text => latin1.decode(encode(text));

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
