// Loads the WebAssembly build of Netscape's 1998 engine and opens pages with it.
// Works in a browser and in node; `read` turns a file name into its bytes.
import createInstance from "./layout98.mjs";
import { charset as charsetNamed, read as readText } from "./charset.js";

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

const NOTHING = { status: 0, type: "", bytes: new Uint8Array(0) };
const NO_FILES = { ready: () => NOTHING };

// Gives open(html, options), where html is bytes.  It returns a Page.
//
// charset says what the bytes mean; see charset.js.  files is where the page gets
// its images, scripts, style sheets and layers.  Each function takes a request,
// { address, kind, referer }, and gives a reply, { status, type, bytes }, whose
// status is HTTP's or 0:
//   ready(request)     at once, or null if it takes time; the other two are then used
//   fetch(request)     a promise of the reply
//   fetchNow(request)  the reply, however long that takes; the page can do nothing else
export async function loadEngine(read = fetchBytes) {
  const [code, ...fonts] = await Promise.all(
    [read("layout98.wasm"), ...FONTS.map(name => read(`fonts/${name}`))]);
  const compiled = await WebAssembly.compile(code);

  // The engine keeps a page's state in global variables, so every page gets its
  // own instance.  The compiled code and the font files are shared.
  return async function open(html, { width, height, address = "file:page.html",
    ask = askPerson, files = NO_FILES, charset = charsetNamed("windows-1252") }) {
    const messages = [];
    let module, page;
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
        const answer = ask(...texts.map(at => stringAt(module, at, charset)));
        return answer === null ? 0 : copyString(module, answer, charset);
      },
      fetchNow: id => page.fetchNow(id),
      print: line => messages.push(line),
      printErr: line => messages.push(line),
    });
    page = new Page(engine, messages, files, charset);
    page.open(html, width, height, address);
    return page;
  };
}

function stringAt({ HEAPU8 }, at, charset) {
  return at ? charset.decode(HEAPU8.slice(at, HEAPU8.indexOf(0, at))) : null;
}

function copyString(engine, text, charset) {
  const bytes = charset.encode(text.replaceAll("\0", "")), at = engine._malloc(bytes.length + 1);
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
const KINDS = ["image", "script", "style", "html"];	// FETCH_IMAGE... in host/host.h
const PATIENCE = 40;	// ms to wait for more files after one came, to lay out once for all

// One open page.  Drop it to close it.  Points and sizes are in pixels from the
// top left of the document; a control is named by its place in controls().
//
// Scripts run inside most of these calls, and can change anything, even replace
// the document.  So after each: look at changed(), the size and the title again;
// see if controlsVersion is another; and ask request(), go(), wanted() and
// scrollTo() what the script wants of the browser.
//
// The page is there before all of its files are.  When some have come, onFiles is
// called, and the next call of timers() gives them to the page, which goes on from
// where it had to stop.
export class Page {
  #engine;
  #files;			// where linked files come from
  #requests = new Map();	// those that have not come: id -> request
  #unasked = [];		// ids of requests that nobody has been asked for
  #arrived = [];		// [id, reply], not yet given to the page
  #waiting;			// the timer until onFiles
  #attached = new Map();	// what has been chosen in file controls
  #filling = null;		// what fill() has yet to put into controls to come

  constructor(engine, messages, files, charset) {
    this.#engine = engine;
    this.#files = files;
    this.messages = messages;
    this.charset = charset;
    this.onFiles = null;
  }

  // For loadEngine only.
  open(html, width, height, address) {
    this.address = address;
    const table = this.#copy(new Uint8Array(this.charset.table.buffer));
    this.#call("charset", table);
    this.#engine._free(table);
    const copy = this.#copy(html);
    const drawn = this.#call("open", address, copy, html.length, width, height);
    this.#engine._free(copy);
    if (!drawn) throw new Error(this.messages.join("\n") || "the page could not be drawn");
    // Time stands still while there are files that can be had at once, so that a
    // page which has them all is always the same.
    do this.#call("timers"); while (this.#pump());
    this.#call("go_live");
  }

  #copy(bytes) {
    const at = this.#engine._malloc(bytes.length || 1);
    if (!at) throw new Error("out of memory");
    this.#engine.HEAPU8.set(bytes, at);
    return at;
  }

  // ---- files ----

  // How many files the page still waits for.
  get loading() { return this.#requests.size; }

  // Notes what the page asks for.
  #collect() {
    const fresh = [];
    for (let id; (id = this.#call("fetch"));) {
      const request = { address: this.#addressAt(this.#call("fetch_address")),
        referer: this.#addressAt(this.#call("fetch_referer")) || this.address,
        kind: KINDS[this.#call("fetch_kind")] };
      this.#requests.set(id, request);
      fresh.push(id);
    }
    return fresh;
  }

  // Asks for what the page wants and gives it what has come.  Returns whether that
  // was anything.
  #pump() {
    for (const id of [...this.#unasked.splice(0), ...this.#collect()]) {
      const request = this.#requests.get(id), reply = request && this.#files.ready(request);
      if (!request) continue;				// fetchNow got it
      if (reply) this.#arrived.push([id, reply]);
      else this.#files.fetch(request).then(reply => this.#came(id, reply),
        () => this.#came(id, NOTHING));
    }
    const some = this.#arrived.splice(0);
    some.forEach(([id, reply]) => this.#deliver(id, reply));
    return some.length > 0;
  }

  #came(id, reply) {
    if (!this.#requests.has(id)) return;		// fetchNow was faster
    this.#arrived.push([id, reply]);
    this.#waiting ??= setTimeout(() => {
      this.#waiting = undefined;
      this.onFiles?.();
    }, PATIENCE);
  }

  #deliver(id, { status, type, bytes }) {
    const request = this.#requests.get(id);
    if (!request) return;
    this.#requests.delete(id);
    if (request.kind !== "image" && status) {
      const { text, from } = readText(bytes, type, this.charset.name);
      if (from !== this.charset.name) bytes = this.charset.encode(text);
    }
    const at = this.#copy(bytes);
    this.#call("arrived", id, status, type.replace(/;.*/s, "").trim().toLowerCase(), at, bytes.length);
    this.#engine._free(at);
  }

  // A script waits for layout, and layout for this file.  Called by the engine.
  fetchNow(id) {
    this.#unasked.push(...this.#collect());
    const request = this.#requests.get(id);
    if (!request) return 0;
    let reply = this.#arrived.find(([other]) => other === id)?.[1];
    try {
      reply ??= this.#files.ready(request) ?? this.#files.fetchNow(request);
    } catch (error) {
      this.messages.push(`${request.address}: ${error.message}`);
    }
    this.#deliver(id, reply ?? NOTHING);
    return 1;
  }

  get width() { return this.#call("width"); }
  get height() { return this.#call("height"); }
  get title() { return this.#string(this.#call("title")); }
  // The text for the bottom of the window: a link's address, or a script's words.
  get status() { return this.#string(this.#call("status")) ?? ""; }

  // Take in the files that have come and run the timers that are due.  Returns how
  // many ms until the next, or -1.
  timers() {
    let next;
    do next = this.#call("timers"); while (this.#pump());
    this.#fillMore();
    return next;
  }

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
      const at = copyString(engine, arg, this.charset);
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

  #string(at) { return stringAt(this.#engine, at, this.charset); }

  // An address to fetch.  Its server knows the bytes that the page has, not our
  // reading of them.
  #addressAt(at) {
    if (!at) return null;
    const { HEAPU8 } = this.#engine;
    return Array.from(HEAPU8.subarray(at, HEAPU8.indexOf(0, at)), c => c < 0x80
      ? String.fromCharCode(c) : `%${c.toString(16).toUpperCase()}`).join("");
  }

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
      address: this.#addressAt(this.#call("request_address")),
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
    this.#attached.set(name, bytes);
    this.type(i, name);
    this.chosen(i);
  }

  // What has been filled in, for another Page of the same document.
  filled() {
    const controls = this.controls();
    return { files: this.#attached,
      controls: [...controls, ...(this.#filling ?? []).slice(controls.length)] };
  }

  // Controls that are still to come are filled in when they do.
  fill({ files, controls }) {
    for (const [name, bytes] of files) {
      this.#engine.FS.writeFile(`/files/${name}`, bytes);
      this.#attached.set(name, bytes);
    }
    this.#filling = controls;
    this.#filled = 0;
    this.#fillMore();
  }

  #filled = 0;
  #fillMore() {
    if (!this.#filling) return;
    const now = this.controls(), from = this.#filled;
    for (; this.#filled < Math.min(now.length, this.#filling.length); this.#filled++) {
      const i = this.#filled, was = this.#filling[i], is = now[i];
      if (is.type !== was.type || is.name !== was.name) continue;	// the source was edited
      if (is.text !== was.text && TEXT.has(is.type)) this.type(i, was.text);
      if (is.on !== was.on) this.toggle(i, was.on);
      if (is.options.length === was.options.length)
        was.options.forEach(({ on }, k) => { if (on !== is.options[k].on) this.choose(i, k, on); });
      if (was.first || was.left) this.scroll(i, was.first, was.left);
    }
    if (this.#filled > from) this.#call("filled");
    if (this.#filled === this.#filling.length || !this.loading) this.#filling = null;
  }
}

const TEXT = new Set(["text", "password", "file", "textarea"]);
