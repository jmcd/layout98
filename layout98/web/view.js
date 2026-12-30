// Shows a Page in an element that scrolls, and passes on what is done to it.
//
// The canvas holds the whole document and the browser scrolls it.  The mouse
// goes to the engine, which finds links by itself.  The engine also keeps the
// value of every form control and draws it; an invisible HTML control over each
// one gives it the keyboard, focus, selection, clipboard and accessibility.
// Only a text field being edited shows its HTML control.

const RING = 2, WELL = 4, MARGIN = 5;		// RING, RING + SHADOW, TEXT_MARGIN in host/form.c
const LABEL = 2, BAR = 15, ARROW = 14, SLIDER = 6;

export class View {
  #canvas = document.createElement("canvas");
  #box = document.createElement("div");
  #context = this.#canvas.getContext("2d");
  #inputs = [];		// the HTML control over each of the page's

  // onRequest gets a Page.request(), onLink a link's address or null, and
  // onError an Error, after which the page no longer responds.
  constructor(pane, { onRequest, onLink, onError }) {
    this.pane = pane;
    this.page = null;
    this.on = { request: onRequest, link: onLink, error: onError };
    this.#box.className = "page";
    this.#canvas.setAttribute("role", "img");
    this.#box.append(this.#canvas);
    pane.append(this.#box);
    this.#listen();
  }

  show(page) {
    const focused = this.#inputs.findIndex(input => input.main === document.activeElement);
    this.page = page;
    this.#canvas.width = page.width;
    this.#canvas.height = page.height;
    this.#box.style.width = `${page.width}px`;
    this.#canvas.setAttribute("aria-label", page.title || "Untitled page");
    this.#canvas.style.cursor = "";
    this.on.link(null);
    this.#inputs.forEach(input => input.box.remove());
    this.#inputs = page.controls().map((control, i) => this.#place(control, i));
    this.#inputs.forEach(({ box }) => this.#box.append(box));
    this.#sync();
    this.paint();
    return focused;
  }

  focus(i) { this.#inputs[i]?.main.focus({ preventScroll: true }); }

  paint() {
    const { page } = this, dirty = page.changed();
    if (!dirty) return;
    this.#context.putImageData(new ImageData(page.pixels, page.width, page.height), 0, 0,
      dirty.x, dirty.y, dirty.width, dirty.height);
  }

  // Do something to the page, then show what came of it.
  #do(action) {
    const { page } = this;
    if (!page) return;
    try {
      action(page);
      this.paint();
      const request = page.request();
      if (request) this.on.request(request);
    } catch (error) {
      this.page = null;
      this.on.error(error);
    }
  }

  #listen() {
    const canvas = this.#canvas;
    const mouse = (type, event, x = event.offsetX, y = event.offsetY) => this.#do(page => {
      const link = page[type](Math.floor(x), Math.floor(y));
      canvas.style.cursor = link === null ? "" : "pointer";
      this.on.link(link);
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
          if (event.key === "Enter" && !event.isComposing && control.submits)
            this.#do(page => page.submit(i));
        });
        if (control.type === "file") {
          const file = add("input", { type: "file" });
          file.setAttribute("aria-label", "Browse");
          place(file, width - control.browse, 0, control.browse, height);
          this.#pushable(file, i);
          file.addEventListener("change", async () => {
            const { page } = this, [chosen] = file.files;
            if (!chosen) return;
            const bytes = new Uint8Array(await chosen.arrayBuffer());
            if (page !== this.page) return;
            this.#do(() => page.attach(i, chosen.name, bytes));
            this.#sync();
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
          if (select.options[k].selected !== option.on) select.options[k].selected = option.on;
        });
        select.addEventListener("change", () => this.#do(page => {
          [...select.options].forEach((option, k) => page.choose(i, k, option.selected));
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
        toggle.addEventListener("change", () => {
          this.#do(page => page.click(i));
          this.#sync();
        });
        break;
      }
      default: {
        const button = input.main = add("button", { type: "button", textContent: control.text });
        place(button, 0, 0, width, height);
        this.#pushable(button, i);
        button.addEventListener("click", () => {
          this.#do(page => page.click(i));
          this.#sync();		// it may have been a reset
        });
      }
    }
    if (control.name && input.main.tagName !== "BUTTON")
      input.main.setAttribute("aria-label", control.name);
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
    input.update = now => {
      const text = now.text.replace(/\r\n?/g, "\n");
      if (main.value !== text) main.value = text;
    };
    main.addEventListener("input", () => this.#do(page => page.type(i, main.value)));
    // Show what the engine made of characters it does not have.
    main.addEventListener("blur", () => this.#sync());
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
    if (!this.page) return;
    const now = this.page.controls();
    this.#inputs.forEach((input, i) => { if (now[i]) input.update(now[i]); });
  }

  // Scroll lists and text areas to where the page has them, once they are shown.
  restoreScroll() { this.#inputs.forEach(input => input.restore?.()); }
}

function place(element, x, y, width, height) {
  Object.assign(element.style, { left: `${x}px`, top: `${y}px`,
    width: `${Math.max(0, width)}px`, height: `${Math.max(0, height)}px` });
}
