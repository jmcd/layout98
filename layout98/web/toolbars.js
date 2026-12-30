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

// The window around the page: what its toolbars and its status bar show.  What the
// buttons do is up to index.html.
const $ = id => document.getElementById(id);

export class Toolbars {
  #hint = null;		// about the button that the mouse is on
  #said = "";		// by the page: a link's address, or a script's words
  #news = "";		// how loading goes

  constructor() {
    const about = target => target.closest?.("[data-hint]:not(:disabled)")?.dataset.hint ?? null;
    for (const type of ["pointerover", "focusin"])
      $("toolbox").addEventListener(type, event => { this.#hint = about(event.target); this.#show(); });
    for (const type of ["pointerleave", "focusout", "click"])
      $("toolbox").addEventListener(type, () => { this.#hint = null; this.#show(); });
    for (const tab of document.querySelectorAll(".tab"))
      tab.addEventListener("click", () => this.#fold(tab));
    this.#edited();
    $("address").addEventListener("input", () => this.#edited());
    $("proxy").addEventListener("dragstart", event => {
      event.dataTransfer.setData("text/uri-list", this.address);
      event.dataTransfer.setData("text/plain", this.address);
    });
  }

  #fold(tab) {
    const bar = tab.parentElement, folded = bar.classList.toggle("folded");
    $("toolbox").classList.toggle("folded", !!document.querySelector(".bar.folded"));
    tab.setAttribute("aria-expanded", !folded);
    tab.title = `${folded ? "Show" : "Hide"} the ${bar.getAttribute("aria-label")}`;
  }

  // Where the page on show came from.
  address = "";
  arrived(address) {
    this.address = $("address").value = address;
    this.#edited();
  }
  #edited() { $("label").textContent = $("address").value === this.address ? "Location:" : "Go To:"; }

  // A button that goes dead under the keyboard would leave it nowhere.
  enable(id, on) {
    const button = $(id);
    if (!on && button === document.activeElement) $("window").focus({ preventScroll: true });
    button.disabled = !on;
  }

  // done is how much of the page has come, from 0 to 1, or null if nobody knows.
  loading(news, done = null) {
    document.body.classList.add("busy");
    this.enable("stop", true);
    this.#tell(news);
    this.#progress(done);
  }
  idle(news) {
    document.body.classList.remove("busy");
    this.enable("stop", false);
    this.#tell(news);
    this.#progress(0);
  }

  #progress(done) {
    const percent = done === null ? "" : `${Math.round(done * 100)}%`;
    $("progress").classList.toggle("waiting", done === null);
    $("progress").style.setProperty("--done", percent || "0%");
    $("progress").lastElementChild.textContent = done ? percent : "";
  }
  #tell(news) {
    if (news === this.#news) return;
    this.#news = $("news").textContent = news;
    this.#show();
  }
  say(words) {
    this.#said = words;
    this.#show();
  }
  #show() { $("status").textContent = this.#hint ?? (this.#said || this.#news); }
}
