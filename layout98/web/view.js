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

// Shows a Page in an element that scrolls, and passes on what is done to it.
//
// Each frame has a Pane: an element that scrolls, with a canvas that holds the
// frame's whole document, on which lie the Panes of the frames in it.  The mouse
// goes to the engine, which finds links by itself.  The engine also keeps the
// value of every form control and draws it; an invisible HTML control over each
// one gives it the keyboard, focus, selection, clipboard and accessibility.
// Only a text field being edited shows its HTML control.
//
// Any action can run scripts, which can change anything in any frame, so every
// action ends by bringing all of this into line with the page again.

const RING = 2, WELL = 4, MARGIN = 5;		// RING, RING + SHADOW, TEXT_MARGIN in host/form.c
const LABEL = 2, BAR = 15, ARROW = 14, SLIDER = 6;

// The window.
export class View {
  #top;			// its Pane
  #busy = false;
  #waiting = [];	// actions that came up during another
  #timer;

  // onRequest gets a Frame and its request(), onGo how far to go in the history, and
  // onError an Error, after which the page no longer responds.  onUpdate is
  // called after each action: the title, size, status or messages may differ.
  constructor(element, { onRequest, onGo, onUpdate, onError }) {
    this.element = element;
    this.page = null;
    this.used = false;		// whether anyone has done anything to the page yet
    this.on = { request: onRequest, go: onGo, update: onUpdate, error: onError };
    element.classList.add("pane");
    for (const type of ["pointerdown", "keydown"])
      element.addEventListener(type, () => { this.used = true; }, { capture: true, passive: true });
  }

  // How wide the browser's scroll bars are.  Some take no room.
  static get bar() {
    const probe = document.createElement("div");
    probe.className = "pane";
    probe.style.cssText = "position:absolute;visibility:hidden;width:100px;height:100px;overflow:scroll";
    document.body.append(probe);
    const bar = probe.offsetWidth - probe.clientWidth;
    probe.remove();
    return bar;
  }

  // Follow with start().  The frames' goals say where to scroll them.
  show(page) {
    clearTimeout(this.#timer);
    this.#top?.remove();
    this.page = page;
    this.used = false;
    page.onFiles = () => { if (page === this.page) this.start(); };
    this.#waiting = [];
    this.link = null;
    this.#top = new Pane(this, page, this.element);
    this.#top.sync();
  }

  // Do what scripts asked for while the page was opening, take in files that have come
  // since, and start its timers.
  start() { this.do(() => {}); }

  // Where the keyboard is: the places of frames, each in the one before, and that of a
  // control or -1; or null if it is elsewhere.  Then put it there in another Page.
  get focused() { return this.#top?.focused ?? null; }
  focus(where) { if (where) this.#top?.focus(where); }

  // Do something to the page, then show what came of it.  Moving the focus and
  // alert boxes can cause events in the middle of this; those wait their turn.
  do(action) {
    if (!this.page) return;
    this.#waiting.push(action);
    if (this.#busy) return;
    this.#busy = true;
    try {
      for (let next; this.page && (next = this.#waiting.shift());) this.#act(next);
    } catch (error) {
      this.page = null;
      this.#waiting = [];
      clearTimeout(this.#timer);
      this.on.error(error);
    } finally {
      this.#busy = false;
    }
  }

  #act(action) {
    const { page } = this;
    this.#top.scrolled();
    action();
    const wait = page.timers();
    clearTimeout(this.#timer);
    if (wait >= 0) this.#timer = setTimeout(() => this.start(), Math.min(wait, 0x7fffffff));
    this.#top.sync();
    this.on.update(page, this.link);
    const requests = page.all().map(frame => [frame, frame.request()]), distance = page.go();
    for (const [frame, request] of requests) if (request && page === this.page) this.on.request(frame, request);
    if (distance && !requests.some(([, request]) => request)) this.on.go(distance);
  }
}

// What a frame shows, and the window itself.
class Pane {
  #canvas = document.createElement("canvas");
  #box = document.createElement("div");
  #context = this.#canvas.getContext("2d");
  #inputs = [];		// the HTML control over each of the page's
  #version;		// the frame.controlsVersion they are for
  #inner = [];		// the Panes of its frames
  #stop = new AbortController();	// for listeners on the window's element

  constructor(view, frame, element = document.createElement("div")) {
    this.view = view;
    this.frame = frame;
    this.element = element;
    this.#box.className = "page";
    this.#canvas.setAttribute("role", "img");
    this.#box.append(this.#canvas);
    element.append(this.#box);
    if (frame.parent) {
      element.className = "pane frame";
      element.tabIndex = 0;
    }
    this.#listen();
  }

  remove() {
    this.#stop.abort();
    this.#inner.forEach(pane => pane.remove());
    this.#inputs.forEach(input => { input.gone = true; });
    if (this.frame.parent) this.element.remove();
    else this.#box.remove();
  }

  #do(action) {
    this.view.do(() => { if (!this.frame.gone) action(this.frame); });
  }

  // Tell the page where the browser has scrolled it.
  scrolled() {
    this.frame.scrolled(this.element.scrollLeft, this.element.scrollTop);
    this.#inner.forEach(pane => pane.scrolled());
  }

  // Bring everything into line with the page.
  sync() {
    const { frame, element } = this;
    const { x, y, width, height, bars, border, frameset } = frame.place;
    if (frame.parent) {
      place(element, x, y, width, height);
      element.style.overflowX = bars & 2 ? "scroll" : "hidden";
      element.style.overflowY = bars & 1 ? "scroll" : "hidden";
      element.classList.toggle("bordered", border > 0);
      element.setAttribute("aria-label", frame.title || frame.name || "A frame");
    } else element.classList.toggle("frameset", !!frameset);
    this.#paint();

    const now = frame.frames, gone = this.#inner.filter(pane => !now.includes(pane.frame));
    gone.forEach(pane => pane.remove());
    this.#inner = now.map(inner => this.#inner.find(pane => pane.frame === inner) ?? new Pane(this.view, inner));
    this.#inner.forEach(pane => {
      if (!pane.element.isConnected) this.#box.append(pane.element);
      pane.sync();
    });

    if (frame.controlsVersion !== this.#version) this.#rebuild();
    else this.#sync();
    const wanted = frame.wanted(), input = this.#inputs[wanted?.control];
    if (input && wanted.what === "focus") this.#focus(wanted.control);
    if (input && wanted.what === "blur") input.main.blur();
    if (input && wanted.what === "select" && selection(input.main)) {
      input.selecting = true;		// by the script, which knows
      input.main.select();
    }
    const at = frame.scrollTo();
    if (at) element.scrollTo(at.x, at.y);
    this.#settle();
  }

  // Scroll to where the page should be, its frame.goal: { x, y }, or { address } of an
  // anchor.  While its files are coming it grows and things move about, so this holds
  // until they are here or someone scrolls it.
  #settle() {
    const { goal } = this.frame;
    if (!goal) return;
    const { x, y } = "x" in goal ? goal
      : goal.address.includes("#") && this.frame.locate(goal.address) || { x: 0, y: 0 };
    this.element.scrollTo(x, y);
    this.frame.position = { x: this.element.scrollLeft, y: this.element.scrollTop };
    if (!this.view.page.loading) this.frame.goal = null;
  }

  get focused() {
    const i = this.#inner.findIndex(({ element }) => element.contains(document.activeElement));
    if (i >= 0) return [i, ...this.#inner[i].focused];
    return this.element.contains(document.activeElement)
      ? [this.#inputs.findIndex(input => input.main === document.activeElement)] : null;
  }
  focus([first, ...rest]) {
    if (rest.length) this.#inner[first]?.focus(rest);
    else if (first >= 0) this.#focus(first);
    else this.element.focus({ preventScroll: true });
  }
  #focus(i) { this.#inputs[i]?.main.focus({ preventScroll: true }); }

  // The page has other controls now, or they have moved.
  #rebuild() {
    const focused = this.#inputs.findIndex(input => input.main === document.activeElement);
    const old = this.#inputs;
    const chosen = focused >= 0 && selection(old[focused].main);
    old.forEach(input => { input.gone = true; });
    old.forEach(input => input.box.remove());
    this.#version = this.frame.controlsVersion;
    this.#inputs = this.frame.controls().map((control, i) => this.#place(control, i));
    this.#inputs.forEach(({ box }) => this.#box.append(box));
    this.#sync();
    // Scroll lists and text areas to where the page has them, now that they are shown.
    this.#inputs.forEach(input => input.restore?.());
    const now = this.#inputs[focused];
    if (now?.main.type !== old[focused]?.main.type || !now) return;
    now.focused = true;	// scripts have heard of it
    this.#focus(focused);
    if (chosen) now.main.setSelectionRange(...chosen);
  }

  #paint() {
    const { frame } = this, canvas = this.#canvas;
    const { width, height } = frame;
    if (canvas.width !== width || canvas.height !== height || !this.#box.style.width) {
      canvas.width = width;
      canvas.height = height;
      this.#box.style.width = `${width}px`;
    }
    const dirty = frame.changed();
    if (!dirty) return;
    canvas.setAttribute("aria-label", frame.title || "Untitled page");
    this.#context.putImageData(new ImageData(frame.pixels, width, height), 0, 0,
      dirty.x, dirty.y, dirty.width, dirty.height);
  }

  #listen() {
    const canvas = this.#canvas, { signal } = this.#stop;
    let line = null;		// shows where an edge between frames is being dragged to
    const mouse = (type, event, x = event.offsetX, y = event.offsetY) => this.#do(frame => {
      this.view.link = frame[type](Math.floor(x), Math.floor(y));
      const { edge } = frame;
      canvas.style.cursor = edge ? edge === "vertical" ? "col-resize" : "row-resize"
        : this.view.link === null ? "" : "pointer";
      if (type === "press" && edge) {
        line = document.createElement("div");
        line.className = "dragged";
        this.#box.append(line);
      }
      if (type === "release") {
        line?.remove();
        line = null;
      }
      if (line && edge === "vertical") place(line, x - 2, 0, 5, frame.height);
      else if (line) place(line, 0, y - 2, frame.width, 5);
    });
    canvas.addEventListener("pointermove", event => mouse("move", event));
    canvas.addEventListener("pointerdown", event => {
      if (event.button || !event.isPrimary) return;
      if (event.pointerType === "mouse") canvas.setPointerCapture(event.pointerId);
      mouse("press", event);
    });
    canvas.addEventListener("pointerup", event => {
      if (!event.button && event.isPrimary) mouse("release", event);
    });
    // Off the page, where letting go follows nothing.
    canvas.addEventListener("pointercancel", event => mouse("release", event, -1, -1));
    canvas.addEventListener("pointerleave", event => mouse("move", event, -1, -1));

    // Before the control itself, which then ignores a key that a script refused.
    // Those of the frames in this one come by here too.
    const key = (event, ...ways) => {
      if (event.target.closest(".pane") !== this.element) return;
      const which = event.key.length === 1 ? this.frame.charset.through(event.key).charCodeAt(0) : KEYS[event.key];
      if (!which || event.isComposing) return;
      const modifiers = event.altKey | event.ctrlKey << 1 | event.shiftKey << 2 | event.metaKey << 3;
      const i = this.#inputs.findIndex(({ box }) => box.contains(event.target));
      this.#do(frame => {
        if (!ways.every(way => frame.key(i, way, which, modifiers))) event.preventDefault();
      });
    };
    this.element.addEventListener("keydown", event => key(event, "down", "press"), { capture: true, signal });
    this.element.addEventListener("keyup", event => key(event, "up"), { capture: true, signal });
    // Someone scrolls it, or is about to.
    for (const type of ["wheel", "touchmove", "pointerdown", "keydown"])
      this.element.addEventListener(type, () => { this.frame.goal = null; }, { capture: true, passive: true, signal });
    this.element.addEventListener("scroll", () => {
      this.frame.position = { x: this.element.scrollLeft, y: this.element.scrollTop };
    }, { passive: true, signal });
  }

  // The HTML control for a control: { box, main, control, update }.
  #place(control, i) {
    const box = document.createElement("div");
    const width = control.width, height = control.height - 2 * control.above;
    box.className = "control";
    place(box, control.x, control.y + control.above, width, height);
    const add = (tag, properties = {}) => {
      const element = Object.assign(document.createElement(tag), properties);
      box.append(element);
      return element;
    };
    const input = { box, control, update() {} };

    switch (control.type) {
      case "text": case "password": case "readonly": case "file": {
        const text = input.main = add("input", {
          type: control.type === "password" ? "password" : "text",
          className: "text", spellcheck: false, autocomplete: "off",
          readOnly: control.type === "readonly",
        });
        if (control.max > 0) text.maxLength = control.max;
        this.#editable(input, i, width - (control.browse && control.browse + MARGIN), height);
        text.addEventListener("keydown", event => {
          if (event.key === "Enter" && !event.isComposing && !event.defaultPrevented && control.submits)
            this.#do(page => page.submit(i));
        });
        if (control.type === "file") {
          const file = add("input", { type: "file" });
          file.setAttribute("aria-label", "Browse");
          place(file, width - control.browse, 0, control.browse, height);
          this.#pushable(file, i);
          file.addEventListener("change", async () => {
            const [chosen] = file.files, doc = this.frame.document();
            if (!chosen) return;
            const bytes = new Uint8Array(await chosen.arrayBuffer());
            if (this.frame.gone || doc !== this.frame.document()) return;
            this.#do(page => page.attach(i, chosen.name, bytes));
          });
        }
        break;
      }
      case "textarea": {
        const text = input.main = add("textarea", { className: "text", spellcheck: false });
        text.style.whiteSpace = control.wrap ? "pre-wrap" : "pre";
        this.#editable(input, i, width - control.bar, height - (control.wrap ? 0 : control.bar));
        this.#scrolls(input, i, text, control.advance);
        this.#scrollbar(box, text, true, width - RING - BAR, RING,
          height - 2 * RING - (control.wrap ? 0 : control.bar), control.line);
        if (!control.wrap)
          this.#scrollbar(box, text, false, RING, height - RING - BAR,
            width - 2 * RING - control.bar, control.advance);
        break;
      }
      case "select": case "list": {
        const list = control.type === "list";
        const select = input.main = add("select", { multiple: !!control.multiple });
        if (list) select.size = Math.max(control.rows, control.multiple ? 1 : 2);
        control.options.forEach(option => {
          const item = new Option(option.text);
          if (list) item.style.cssText = `height:${control.line}px;line-height:${control.line}px`;
          select.add(item);
        });
        input.update = now => now.options.forEach((option, k) => {
          const item = select.options[k];
          if (item.text !== option.text) item.text = option.text;
          if (item.selected !== option.on) item.selected = option.on;
        });
        select.addEventListener("change", () => this.#do(page => {
          [...select.options].forEach((option, k) => page.choose(i, k, option.selected));
          page.chosen(i);
        }));
        if (!list) {
          place(select, 0, 0, width, height);
          break;
        }
        const inset = WELL + LABEL;
        place(select, inset, inset, width - 2 * inset - control.bar, height - 2 * inset);
        this.#scrolls(input, i, select, control.advance);
        if (control.bar)
          this.#scrollbar(box, select, true, width - RING - BAR, RING, height - 2 * RING, control.line);
        break;
      }
      case "checkbox": case "radio": {
        box.classList.add("small");
        const toggle = input.main = add("input", { type: control.type });
        // A group for the arrow keys.  Nameless radio buttons are each alone.
        toggle.name = `${control.layer}/${control.form}/${control.name || `#${i}`}`;
        place(toggle, 0, 0, width, height);
        input.update = now => { toggle.checked = !!now.on; };
        toggle.addEventListener("click", () => this.#do(page => page.click(i)));
        break;
      }
      default: {
        const button = input.main = add("button", { type: "button", textContent: control.text });
        place(button, 0, 0, width, height);
        this.#pushable(button, i);
        input.update = now => { if (button.textContent !== now.text) button.textContent = now.text; };
        button.addEventListener("click", () => this.#do(page => page.click(i)));
      }
    }
    if (control.name && input.main.tagName !== "BUTTON")
      input.main.setAttribute("aria-label", control.name);
    // The whole browser losing the focus is not the control losing it.
    input.main.addEventListener("focus", () => {
      if (input.focused) return;
      input.focused = true;
      this.#do(page => page.focus(i));
    });
    input.main.addEventListener("blur", () => {
      if (input.gone || document.activeElement === input.main) return;
      input.focused = false;
      this.#do(page => page.blur(i));
    });
    return input;
  }

  #editable(input, i, width, height) {
    const { main, control } = input;
    place(main, WELL, WELL, width - 2 * WELL, height - 2 * WELL);
    // The engine's characters are a whole number of pixels wide.  Liberation
    // Mono's are 1229/2048 of its size.
    Object.assign(main.style, {
      padding: `${MARGIN}px`,
      fontSize: `${control.fontPx}px`,
      lineHeight: `${control.line}px`,
      letterSpacing: `${control.advance - control.fontPx * 1229 / 2048}px`,
    });
    // While typing, leave alone what differs only by characters that the engine
    // does not have: they may be the start of one that it has.
    input.update = now => {
      const text = now.text.replace(/\r\n?/g, "\n");
      if (main.value !== text && (!input.focused || this.frame.charset.through(main.value) !== text)) main.value = text;
    };
    main.addEventListener("input", () => {
      const { value } = main;
      this.#do(page => page.type(i, value));
    });
    main.addEventListener("select", () => {
      if (input.selecting) input.selecting = false;
      else this.#do(page => page.selected(i));
    });
  }

  // Tell the engine how far a list or text area is scrolled, in lines and columns.
  #scrolls(input, i, element, advance) {
    const { line } = input.control;
    let first = 0, left = 0;
    element.addEventListener("scroll", () => {
      const y = Math.round(element.scrollTop / line), x = Math.round(element.scrollLeft / advance);
      if (y === first && x === left) return;
      first = y;
      left = x;
      this.#do(page => page.scroll(i, y, x));
    });
    input.restore = () => {
      element.scrollTop = input.control.first * line;
      element.scrollLeft = input.control.left * advance;
    };
  }

  // The scroll bar that the engine draws: arrows at its ends, and a slider.
  #scrollbar(box, element, down, x, y, length, step) {
    const bar = document.createElement("div");
    place(bar, x, y, down ? BAR : length, down ? length : BAR);
    box.append(bar);
    const [top, seen, all] = down ? ["scrollTop", "clientHeight", "scrollHeight"]
      : ["scrollLeft", "clientWidth", "scrollWidth"];
    const drag = event => {
      const track = length - 2 * ARROW, slider = Math.max(SLIDER, track * element[seen] / element[all]);
      const at = (down ? event.offsetY : event.offsetX) - ARROW - slider / 2;
      element[top] = at / (track - slider) * (element[all] - element[seen]);
    };
    bar.addEventListener("pointerdown", event => {
      if (event.button) return;
      event.preventDefault();
      const at = down ? event.offsetY : event.offsetX;
      if (at < ARROW) element[top] -= step;
      else if (at >= length - ARROW) element[top] += step;
      else {
        bar.setPointerCapture(event.pointerId);
        drag(event);
      }
    });
    bar.addEventListener("mousedown", event => event.preventDefault());	// keep the focus
    bar.addEventListener("pointermove", event => {
      if (bar.hasPointerCapture(event.pointerId)) drag(event);
    });
  }

  #pushable(element, i) {
    const hold = on => () => this.#do(page => page.hold(i, on));
    element.addEventListener("pointerdown", event => { if (!event.button) hold(true)(); });
    for (const type of ["pointerup", "pointerleave", "pointercancel"])
      element.addEventListener(type, hold(false));
  }

  // Bring the HTML controls into line with the engine's.
  #sync() {
    const now = this.frame.controls();
    this.#inputs.forEach((input, i) => { if (now[i]) input.update(now[i]); });
  }
}

const KEYS = { Backspace: 8, Tab: 9, Enter: 13, Escape: 27, Delete: 127 };

// The selected part of a text control, or null for any other.
function selection({ selectionStart, selectionEnd }) {
  return Number.isInteger(selectionStart) ? [selectionStart, selectionEnd] : null;
}

function place(element, x, y, width, height) {
  Object.assign(element.style, { left: `${x}px`, top: `${y}px`,
    width: `${Math.max(0, width)}px`, height: `${Math.max(0, height)}px` });
}
