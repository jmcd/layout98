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

// Loads the WebAssembly build of Netscape's 1998 engine and opens pages with it.
// Works in a browser and in node; `read` turns a file name into its bytes.
import createInstance from "./layout98.mjs";
import { charset as charsetNamed, read as readText } from "./charset.js";
import { emptyDocument, lostDocument, makeDocument } from "./document.js";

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
const STOPPED = { ...NOTHING };
const NO_FILES = { ready: () => NOTHING };

// Gives open(html, options), where html is bytes.  It returns a Page.
//
// width and height are the room for the page, beside a scroll bar as wide as bar.
// saved is what snapshot() gave for an earlier Page of the same document, to go on
// from there: its frames get the pages that they had then.
//
// charset says what the bytes mean; see charset.js.  files is where the page gets
// its images, scripts, style sheets, layers and frames.  Each function takes a request,
// { address, kind, referer }, and gives a reply, { status, type, bytes }, whose
// status is HTTP's or 0:
//   ready(request)     at once, or null if it takes time; the other two are then used
//   fetch(request)     a promise of the reply
//   fetchNow(request)  the reply, however long that takes; the page can do nothing else
//   stop()             drop what is being fetched; only Page.stop() needs it
export async function loadEngine(read = fetchBytes) {
  const [code, ...fonts] = await Promise.all(
    [read("layout98.wasm"), ...FONTS.map(name => read(`fonts/${name}`))]);
  const compiled = await WebAssembly.compile(code);

  // The engine keeps some of a window's state in global variables, so whenever the
  // window gets another page, that has its own instance.  The frames of a page are
  // all in its instance, or their scripts could not reach each other.  The compiled
  // code and the font files are shared.
  return async function open(html, { width, height, bar = 0, address = "file:page.html",
    ask = askPerson, files = NO_FILES, charset = charsetNamed("windows-1252"), saved = null }) {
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
      ask(frame, ...texts) {
        const { charset } = page.frame(frame) ?? page;
        const answer = ask(...texts.map(at => stringAt(module, at, charset)));
        return answer === null ? 0 : copyString(module, answer, charset);
      },
      fetchNow: id => page.fetchNow(id),
      print: line => messages.push(line),
      printErr: line => messages.push(line),
    });
    page = new Page(engine, messages, files, charset);
    page.open(html, width, height, bar, address, saved);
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

// An address to fetch.  Its server knows the bytes that the page has, not our
// reading of them.
function bytesAt({ HEAPU8 }, at) {
  return at ? Array.from(HEAPU8.subarray(at, HEAPU8.indexOf(0, at)), c => c < 0x80
    ? String.fromCharCode(c) : `%${c.toString(16).toUpperCase()}`).join("") : null;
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
const EDGES = [null, "vertical", "horizontal"];
const KINDS = ["image", "script", "style", "html", "frame"];	// FETCH_IMAGE... in host/host.h
const PLACE = ["id", "parent", "index", "x", "y", "width", "height", "bars", "border",
  "documents", "resized", "frameset", "charset"];	// web_frames in host/web.c
const PATIENCE = 40;	// ms to wait for more files after one came, to lay out once for all

// The page in one frame, or in the window.  Points and sizes are in pixels from the
// top left of its document; a control is named by its place in controls().
//
// Scripts run inside most of these calls, and can change anything in any frame, even
// replace documents and remove frames.  So after each, call timers() of the Page, and
// then look at all of its frames again: their changed(), size and title; see if
// controlsVersion is another; and ask request(), wanted() and scrollTo() what the
// script wants of the browser.
export class Frame {
  #engine;
  #attached = new Map();	// what has been chosen in file controls
  #filling = null;		// what fill() has yet to put into controls to come
  #written = null;		// the last document() that scripts wrote

  constructor(page, engine, place) {
    this.page = page ?? this;		// the window's
    this.#engine = engine;
    // Where it is in its parent, in pixels: x, y, width and height, inside a border of
    // so many.  bars is 1 for a scroll bar down its side, 2 for one along the bottom, 3
    // for both.  frameset says that it has frames, and no more to show.
    this.place = place;
    this.parent = null;
    this.frames = [];			// those in it, in the order of the HTML
    this.gone = false;
    this.src = "";			// the address in its <FRAME> tag
    this.name = "";
    this.doc = null;			// what was loaded; see document.js
    this.saved = null;			// what restore() was given
    this.restored = null;		// place.documents just after that, until all is loaded
    this.goal = null;			// where it should be scrolled to; see view.js
    this.position = { x: 0, y: 0 };	// where it is
  }

  // Put a document in this frame.  request is the number of the file it answers.
  // Whatever scripts asked to load there is forgotten.
  load(doc, request = 0) {
    this.doc = doc;
    this.saved = this.restored = this.goal = null;
    const table = this.#copy(new Uint8Array(doc.charset.table.buffer));
    this.page.charsets.set(this.#call("charset", table), this.charset = doc.charset);
    this.#engine._free(table);
    const html = doc.charset.encode(doc.html), copy = this.#copy(html);
    const wanted = this.#call("load", request, doc.address, copy, html.length);
    this.#engine._free(copy);
    this.page.refresh();
    return !!wanted;
  }

  // The document that is in it: another object means another document.
  document() {
    const at = this.#call("written");
    if (!at) return this.doc;
    const length = this.#call("written_size"), { documents } = this.place;
    if (this.#written?.documents !== documents || this.#written.length !== length)
      this.#written = { documents, length, doc: { files: this.doc?.files,
        address: this.doc?.address || this.src, charset: this.charset,
        html: this.charset.decode(this.#engine.HEAPU8.slice(at, at + length)) } };
    return this.#written.doc;
  }

  // Everything to know to show it again as it is, with all that is in it.  What has
  // been filled in is kept with the document, for all who have that.
  snapshot() {
    const doc = this.document(), { x, y } = "x" in (this.goal ?? {}) ? this.goal : this.position;
    if (doc) doc.filled = this.filled();
    return { doc, src: this.src, x, y, frames: this.frames.map(frame => frame.snapshot()) };
  }

  // Go back to a snapshot.  Frames that still have what they had then are left alone.
  // Returns the frames whose pages it does not have, as they had not come then.
  restore(saved) {
    const same = this.doc && this.document() === saved.doc;
    if (!saved.doc) return [this];
    if (!same) {
      this.load(saved.doc);
      if (saved.doc.filled) this.fill(saved.doc.filled);
      this.saved = saved;
      this.restored = { documents: this.place.documents };
      this.page.adopt();
    }
    this.goal = { x: saved.x, y: saved.y };
    return same ? this.frames.flatMap((frame, i) => saved.frames[i] ? frame.restore(saved.frames[i]) : []) : [];
  }

  // For Page only: scripts may have changed it while its frameset was loading, as
  // they did the first time, but since then it had gone on.
  settle() {
    const { restored, saved } = this;
    if (!restored) return;
    this.restored = null;
    this.request();
    if (restored.documents === this.place.documents) return;
    this.load(saved.doc);
    if (saved.doc.filled) this.fill(saved.doc.filled);
    this.saved = saved;
    this.goal = { x: saved.x, y: saved.y };
    this.page.adopt();
  }

  #copy(bytes) {
    const at = this.#engine._malloc(bytes.length || 1);
    if (!at) throw new Error("out of memory");
    this.#engine.HEAPU8.set(bytes, at);
    return at;
  }

  // Text arguments are handed over as C strings.  A frame that is gone answers 0.
  #call(name, ...args) {
    const engine = this.#engine, copies = [];
    const plain = args.map(arg => {
      if (typeof arg !== "string") return Number(arg);
      const at = copyString(engine, arg, this.charset);
      copies.push(at);
      return at;
    });
    try {
      return engine._web_frame(this.place.id) ? engine[`_web_${name}`](...plain) : 0;
    } catch (error) {
      throw new Error([...this.page.messages, `the engine stopped: ${error.message ?? error}`].join("\n"));
    } finally {
      copies.forEach(at => engine._free(at));
    }
  }

  #string(at) { return stringAt(this.#engine, at, this.charset); }

  #addressAt(at) { return bytesAt(this.#engine, at); }
  #numbers(at, count) {
    return at ? [...this.#engine.HEAP32.subarray(at >> 2, (at >> 2) + count)] : null;
  }

  get width() { return this.#call("width"); }
  get height() { return this.#call("height"); }
  get title() { return this.#string(this.#call("title")); }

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

  // What a script asked for, once: where to scroll to, or null; { control, what } with
  // "focus", "blur" or "select", or null.
  scrollTo() {
    const at = this.#numbers(this.#call("scroll_to"), 2);
    return at && { x: at[0], y: at[1] };
  }
  wanted() {
    const control = this.#call("wanted");
    return control < 0 || this.gone ? null : { control, what: WANTS[this.#call("wants")] };
  }
  scrolled(x, y) {					// it is there now
    this.position = { x, y };
    this.#call("scrolled", Math.round(x), Math.round(y));
  }

  // ---- links ----

  // Each returns the address of the link under the mouse, or null.  An image
  // that submits a form is a link with the address "".
  move(x, y) { return this.#mouse(MOVE, x, y); }
  press(x, y) { return this.#mouse(DOWN, x, y); }
  release(x, y) { return this.#mouse(UP, x, y); }
  #mouse(type, x, y) {
    if (type !== MOVE) this.page.touched();
    this.#call("mouse", type, x, y);
    return this.#string(this.#call("link"));
  }

  // The edge between frames under the mouse, if it can be dragged: "vertical" or
  // "horizontal", or else null.  Press, move and release drag it, anywhere.
  get edge() { return EDGES[this.#call("edge")]; }

  // Where an address is on this page: { x, y }, or null if it is another page's.
  locate(address) {
    const at = this.#numbers(this.#call("locate", address), 2);
    return at && { x: at[0], y: at[1] };
  }

  // What a link, form or script asked to load into this frame, once; or null.
  // target is the name of another window that it was meant for, or "".
  request() {
    if (this.restored || !this.#call("request")) return null;
    const text = name => this.#string(this.#call(`request_${name}`));
    const body = this.#call("request_body");
    return {
      address: this.#addressAt(this.#call("request_address")),
      referer: this.#addressAt(this.#call("request_referer")),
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
  chosen(i) { this.page.touched(); this.#call("chosen", i); }		// after choose
  focus(i) { this.#call("focus", i); }
  blur(i) { this.#call("blur", i); }
  selected(i) { this.#call("select", i); }		// some of the text
  // A key goes "down", "press"es and comes "up".  which is its character's code
  // and modifiers adds 1 for Alt, 2 for Control, 4 for Shift and 8 for Meta.
  // Give -1 for a key pressed outside the controls.  Returns false to ignore it.
  key(i, way, which, modifiers = 0) { return !!this.#call("key", i, KEYS[way], which, modifiers); }
  click(i) { this.page.touched(); this.#call("click", i); }			// a button, checkbox or radio button
  submit(i) { this.page.touched(); this.#call("submit", i); }		// Return in a text field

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
    this.fillMore();
  }

  #filled = 0;
  fillMore() {			// for Page only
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
    if (this.#filled === this.#filling.length || !this.page.loading) this.#filling = null;
  }
}

// What is in the window: a page, which may have frames.  Drop it to close it.
//
// The page is there before all of its files are.  When some have come, onFiles is
// called, and the next call of timers() gives them to the page, which goes on from
// where it had to stop.
export class Page extends Frame {
  #engine;
  #files;			// where linked files come from
  #frames = new Map();		// id -> Frame, parents before their frames
  #requests = new Map();	// files that have not come: id -> { request, frame }
  #unasked = [];		// ids of requests that nobody has been asked for
  #arrived = [];		// [id, reply], not yet given to the page
  #waiting;			// the timer until onFiles
  #stopped = false;		// whether nothing more is fetched, for now

  constructor(engine, messages, files, charset) {
    super(null, engine, { id: 1 });
    this.#engine = engine;
    this.#files = files;
    this.messages = messages;
    this.charset = charset;
    this.charsets = new Map();	// the engine's numbers for them
    this.onFiles = null;
  }

  // For loadEngine only.
  open(html, width, height, bar, address, saved) {
    this.address = address;
    this.saved = saved;
    this.#frames.set(1, this);
    const table = this.#copy(new Uint8Array(this.charset.table.buffer));
    this.charsets.set(this.#call("charset", table), this.charset);
    this.#engine._free(table);
    const copy = this.#copy(html), at = copyString(this.#engine, address, this.charset);
    const drawn = this.#call("open", at, copy, html.length, width, height, bar);
    this.#engine._free(copy);
    this.#engine._free(at);
    if (!drawn) throw new Error(this.messages.join("\n") || "the page could not be drawn");
    // Time stands still while there are files that can be had at once, so that a
    // page which has them all is always the same.
    this.refresh();
    this.timers();
    this.#call("go_live");
  }

  #copy(bytes) {
    const at = this.#engine._malloc(bytes.length || 1);
    if (!at) throw new Error("out of memory");
    this.#engine.HEAPU8.set(bytes, at);
    return at;
  }

  // For what is not about one frame.
  #call(name, ...args) {
    try {
      return this.#engine[`_web_${name}`](...args);
    } catch (error) {
      throw new Error([...this.messages, `the engine stopped: ${error.message ?? error}`].join("\n"));
    }
  }

  // ---- frames ----

  // All of them, this one first and parents before their frames.
  all() { return [...this.#frames.values()]; }
  frame(id) { return this.#frames.get(id); }

  // For Frame only: see which there are now.
  refresh() {
    const { HEAP32 } = this.#engine, start = this.#call("frames") >> 2, seen = new Set();
    const places = Array.from({ length: HEAP32[start] }, (_, i) => Object.fromEntries(
      PLACE.map((name, k) => [name, HEAP32[start + 1 + i * PLACE.length + k]])));
    for (const place of places) {
      const parent = this.#frames.get(place.parent);
      let frame = this.#frames.get(place.id);
      seen.add(place.id);
      if (!frame) {
        frame = new Frame(this, this.#engine, place);
        this.#frames.set(place.id, frame);
        frame.parent = parent;
        frame.charset = this.charsets.get(place.charset) ?? parent.charset;
        this.#engine._web_frame(place.id);
        frame.src = stringAt(this.#engine, this.#call("first"), frame.charset);
        frame.name = stringAt(this.#engine, this.#call("frame_name"), frame.charset);
        // The engine opens these by itself.
        if (/^(about:|javascript:|mocha:|$)/i.test(frame.src))
          frame.doc = emptyDocument(frame.src || "about:blank", this.#filesFor(parent), frame.charset);
      }
      frame.place = place;
    }
    for (const [id, frame] of this.#frames)
      if (!seen.has(id)) {
        frame.gone = true;
        this.#frames.delete(id);
      }
    for (const frame of this.#frames.values()) frame.frames = [];
    for (const frame of this.#frames.values()) frame.parent?.frames.push(frame);
  }

  // For Frame only: give frames that are new what they had in the snapshot of their
  // parent, and those that were dragged to another size their page again, to fit.
  adopt() {
    for (const frame of this.all()) {
      if (frame.gone || !frame.parent) continue;
      const saved = !frame.met && frame.parent.saved?.frames[frame.place.index];
      frame.met = true;
      if (saved?.doc && saved.src === frame.src) frame.restore(saved);
      else if (frame.place.resized && frame.doc) {
        const now = frame.snapshot();
        frame.load(now.doc);		// a new page in any case
        frame.fill(now.doc.filled);
        frame.saved = now;
        frame.restored = { documents: frame.place.documents };
        frame.goal = { x: now.x, y: now.y };
        this.adopt();
      }
    }
  }

  // For Frame only: someone uses the page, so what scripts ask for now counts.
  touched() { for (const frame of this.all()) frame.restored = null; }

  // ---- files ----

  // How many files the page and its frames still wait for.
  get loading() { return this.#requests.size; }

  #filesFor(frame) { return frame?.doc?.files ?? this.#files; }

  // Notes what the page asks for, and what it wants no more.
  #collect() {
    for (const id of this.#requests.keys()) if (!this.#call("awaits", id)) this.#requests.delete(id);
    const fresh = [];
    for (let id; (id = this.#call("fetch"));) {
      const frame = this.#frames.get(this.#call("fetch_frame"));
      const request = { address: bytesAt(this.#engine, this.#call("fetch_address")),
        referer: bytesAt(this.#engine, this.#call("fetch_referer")) || this.address,
        kind: KINDS[this.#call("fetch_kind")] };
      this.#requests.set(id, { request, frame });
      fresh.push(id);
    }
    return fresh;
  }

  // Asks for what the page wants and gives it what has come.  Returns whether that
  // was anything.
  #pump() {
    this.refresh();
    this.adopt();
    for (const id of [...this.#unasked.splice(0), ...this.#collect()]) {
      if (!this.#requests.has(id)) continue;		// fetchNow got it
      const { request, frame } = this.#requests.get(id), files = this.#filesFor(frame);
      const reply = files.ready(request) ?? (this.#stopped ? STOPPED : null);
      if (reply) this.#arrived.push([id, reply]);
      else files.fetch(request).then(reply => this.#came(id, reply), () => this.#came(id, NOTHING));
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

  #deliver(id, reply) {
    if (!this.#requests.has(id)) return;
    const { request, frame } = this.#requests.get(id), charset = frame?.charset ?? this.charset;
    this.#requests.delete(id);
    if (request.kind === "frame") {
      if (frame && !frame.gone) frame.load(this.#documentFor(request, reply, frame), id);
      return;
    }
    let { status, type, bytes } = reply;
    if (request.kind !== "image" && status) {
      const { text, from } = readText(bytes, type, charset.name);
      if (from !== charset.name) bytes = charset.encode(text);
    }
    const at = this.#copy(bytes);
    const name = copyString(this.#engine, type.replace(/;.*/s, "").trim().toLowerCase(), charset);
    this.#call("arrived", id, status, name, at, bytes.length);
    this.#engine._free(name);
    this.#engine._free(at);
  }

  // The first page of a frame.
  #documentFor({ address }, reply, frame) {
    const files = this.#filesFor(frame.parent);
    if (reply === STOPPED) return emptyDocument(address, files);
    if (reply.status === 200 && !reply.bytes.length) return emptyDocument(reply.address ?? address, files);
    try {
      if (reply.problem) throw new Error(reply.problem);
      return makeDocument({ ...reply, address: reply.address ?? address }, files);
    } catch (error) {
      this.messages.push(error.message);
      return lostDocument(address, files);
    }
  }

  // A script waits for layout, and layout for this file.  Called by the engine.
  fetchNow(id) {
    this.#unasked.push(...this.#collect());
    if (!this.#requests.has(id)) return 0;
    const { request, frame } = this.#requests.get(id), files = this.#filesFor(frame);
    let reply = this.#arrived.find(([other]) => other === id)?.[1];
    try {
      reply ??= files.ready(request) ?? (this.#stopped ? STOPPED : files.fetchNow(request));
    } catch (error) {
      this.messages.push(`${request.address}: ${error.message}`);
    }
    this.#deliver(id, reply ?? NOTHING);
    return 1;
  }

  // Take in the files that have come and run the timers that are due.  Returns how
  // many ms until the next, or -1.
  timers() {
    let next;
    do next = this.#call("timers"); while (this.#pump());
    if (!this.loading && this.all().some(frame => frame.restored)) {
      for (const frame of this.all()) if (!frame.gone) frame.settle();
      return this.timers();
    }
    for (const frame of this.all()) frame.fillMore();
    this.refresh();
    return next;
  }

  // Go on without the files that have not come, and without those that turn out to be
  // needed on the way; what the page asks for after that is fetched again.
  stop() {
    const all = new Set([...this.#requests.values()].map(({ frame }) => this.#filesFor(frame)));
    this.#stopped = true;
    try {
      this.#arrived.push(...[...this.#requests.keys()].map(id => [id, STOPPED]));
      this.timers();
    } finally {
      this.#stopped = false;
    }
    for (const files of all) files.stop?.();
  }

  // The text for the bottom of the window: a link's address, or a script's words.
  get status() { return stringAt(this.#engine, this.#call("status"), this.charset) ?? ""; }

  // How far a script asked to go in the history, once, or 0.
  go() { return this.#call("go"); }
}

const TEXT = new Set(["text", "password", "file", "textarea"]);
