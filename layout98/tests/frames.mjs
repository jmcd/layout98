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

// usage: node tests/frames.mjs build/wasm/web
// Pages with frames, through web/engine.js: which frame a link, form or script loads
// into, scripts that reach other frames, going back, resizing, dragging edges and
// character sets.  tests/frames.html, which web.mjs draws, covers how they look.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const web = resolve(process.argv[2]);
const load = name => import(pathToFileURL(`${web}/${name}`));
const { loadEngine } = await load("engine.js");
const { charset } = await load("charset.js");
const { makeDocument } = await load("document.js");
const engine = await loadEngine(name => readFileSync(`${web}/${name}`));
const SITE = "http://test/";
const bytes = text => Uint8Array.from(text, c => c.charCodeAt(0));

// Has these pages, each a string or { type, body }, and gives them at once; but those
// named in late only when come() is called.
class Site {
  asked = [];
  #held = new Map();
  constructor(pages, ...late) { this.pages = pages; this.late = new Set(late); }
  reply({ address }) {
    const page = this.pages[address.replace(SITE, "").replace(/[?#].*/, "")];
    return { status: page === undefined ? 404 : 200, type: page?.type ?? "text/html", address: address.replace(/#.*/, ""),
      bytes: bytes(page?.body ?? page ?? "") };
  }
  ready(request) {
    this.asked.push(request);
    return this.late.has(request.address.replace(SITE, "")) ? null : this.reply(request);
  }
  fetch(request) { return new Promise(done => this.#held.set(request.address, () => done(this.reply(request)))); }
  fetchNow(request) { return this.reply(request); }
  async come(page, name) {
    const heard = new Promise(done => { page.onFiles = done; });
    this.#held.get(SITE + name)();
    await heard;
    page.timers();
  }
}

const size = { width: 640, height: 480 };
const open = (site, name = "top.html", options = {}) => engine(bytes(site.pages[name]),
  { ...size, address: SITE + name, files: site, ask: (kind, text, usual) => usual, ...options }).then(page => {
    page.doc ??= makeDocument(site.reply({ address: SITE + name }), site);
    return page;
  });
const frame = (page, name) => page.all().find(frame => frame.name === name) ?? assert.fail(`no frame ${name}`);
// What scripts can say to a test: the text of the first field in a frame.
const field = frame => frame.controls()[0]?.text;
// The page beside a frameset does what web/index.html does: every request, by frame.
const requests = page => page.all().map(frame => [frame, frame.request()]).filter(([, request]) => request);
function only(page) {
  const all = requests(page);
  assert.equal(all.length, 1, "one request");
  return { frame: all[0][0], ...all[0][1] };
}
function follow(page, site) {
  const { frame, address } = only(page);
  frame.load(makeDocument(site.reply({ address }), site));
  page.timers();
  return frame;
}
function find(frame, address) {
  for (let y = 2; y < frame.height; y += 5)
    for (let x = 2; x < frame.width; x += 8)
      if (frame.move(x, y) === address) return [x, y];
  assert.fail(`no link to ${address}`);
}
function click(frame, name) {
  const at = find(frame, SITE + name);
  frame.press(...at);
  frame.release(...at);
  frame.page.timers();
}
const pixel = (frame, x, y) => [...frame.pixels.subarray((y * frame.width + x) * 4).subarray(0, 3)].join();
const quiet = page => assert.deepEqual(page.messages, []);

const FRAMES = { "top.html": `<TITLE>Top</TITLE><FRAMESET COLS="200,*"><FRAME SRC=nav.html NAME=nav>
<FRAMESET ROWS="50%,*"><FRAME SRC=main.html NAME=main><FRAME SRC=inner.html NAME=low></FRAMESET></FRAMESET>`,
  "nav.html": `<BASE TARGET=main><A HREF=a.html>a</A><BR><A HREF=b.html TARGET=_self>b</A><BR>
<A HREF=c.html TARGET=_top>c</A><BR><A HREF=d.html TARGET=_parent>d</A><BR><A HREF=e.html TARGET=deep>e</A><BR>
<A HREF=f.html TARGET=nowhere>f</A><BR><A HREF=g.html TARGET=_blank>g</A>`,
  "main.html": "<TITLE>Main</TITLE><BODY BGCOLOR=WHITE>main",
  "inner.html": "<FRAMESET COLS='*,*'><FRAME SRC=deep.html NAME=deep><FRAME SRC=main.html NAME=other></FRAMESET>",
  "deep.html": `<A HREF=h.html TARGET=_parent>h</A><BR><A HREF=i.html TARGET=nav>i</A>`,
  "a.html": "<TITLE>A</TITLE><BODY BGCOLOR=RED>a", "b.html": "<TITLE>B</TITLE>b" };

const tests = {
  async "frames are where the frameset puts them"() {
    const page = await open(new Site(FRAMES));
    quiet(page);
    assert.equal(page.title, "Top");
    assert.deepEqual(page.all().map(({ name }) => name), ["", "nav", "main", "low", "deep", "other"]);
    assert.deepEqual(page.frames.map(({ name }) => name), ["nav", "main", "low"]);
    assert.equal(page.place.frameset, 1);
    assert.equal(frame(page, "deep").parent, frame(page, "low"));
    const { x, y, width, height } = frame(page, "main").place, nav = frame(page, "nav").place;
    assert.ok(x > nav.x + nav.width && y < 5 && x + width <= 640 && height < 240);
    assert.equal(nav.width, 195 - 2 * nav.border, "beside an edge of 5");
  },

  async "a link's target says which frame it loads into"() {
    const site = new Site(FRAMES), page = await open(site), nav = frame(page, "nav");
    for (const [name, into] of [["a", "main"], ["b", "nav"], ["c", ""], ["d", ""], ["e", "deep"]]) {
      click(nav, `${name}.html`);
      const request = only(page);
      assert.deepEqual([request.address, request.frame.name, request.target], [`${SITE}${name}.html`, into, ""]);
      assert.equal(request.referer, `${SITE}nav.html`);
      assert.ok(!request.replaces);
    }
    for (const [name, target] of [["f", "nowhere"], ["g", "_blank"]]) {	// the whole window
      click(nav, `${name}.html`);
      const request = only(page);
      assert.deepEqual([request.frame, request.target], [page, target]);
    }
    click(frame(page, "deep"), "h.html");
    assert.equal(only(page).frame.name, "low");
    click(frame(page, "deep"), "i.html");
    assert.equal(only(page).frame.name, "nav");
    quiet(page);
  },

  async "a frame gets another page, and the others stay"() {
    const site = new Site(FRAMES), page = await open(site), main = frame(page, "main"), nav = frame(page, "nav");
    const navDocument = nav.document(), was = main.document();
    click(nav, "a.html");
    assert.equal(follow(page, site), main);
    assert.equal(main.title, "A");
    assert.equal(pixel(main, 200, 100), "255,0,0");
    assert.notEqual(main.document(), was);
    assert.equal(nav.document(), navDocument);
    assert.equal(page.title, "Top");
    quiet(page);
  },

  async "a frame that had frames loses them"() {
    const site = new Site(FRAMES), page = await open(site), low = frame(page, "low"), deep = frame(page, "deep");
    low.load(makeDocument(site.reply({ address: `${SITE}a.html` }), site));
    page.timers();
    assert.ok(deep.gone);
    assert.equal(deep.request(), null);
    assert.equal(deep.width, 0);
    assert.deepEqual(page.all().map(({ name }) => name), ["", "nav", "main", "low"]);
    assert.equal(low.title, "A");
    low.load(makeDocument(site.reply({ address: `${SITE}inner.html` }), site));
    page.timers();
    assert.deepEqual(low.frames.map(({ name }) => name), ["deep", "other"]);
    quiet(page);
  },

  async "a form is sent into another frame"() {
    const site = new Site({ ...FRAMES, "nav.html": `<FORM ACTION=find.cgi TARGET=main><INPUT NAME=q VALUE=x><INPUT TYPE=SUBMIT NAME=go VALUE=Go></FORM>
<FORM ACTION=post.cgi METHOD=POST><INPUT NAME=r VALUE=y></FORM>` }), page = await open(site), nav = frame(page, "nav");
    nav.type(0, "two words");
    nav.click(1);
    page.timers();
    const request = only(page);
    assert.deepEqual([request.frame.name, request.isForm, request.address],
      ["main", true, `${SITE}find.cgi?q=two+words&go=Go`]);
    nav.submit(2);
    page.timers();
    const post = only(page);
    assert.deepEqual([post.frame.name, post.method, String.fromCharCode(...post.body)], ["nav", "POST", "r=y"]);
  },

  async "scripts reach other frames"() {
    const site = new Site({ "top.html": `<SCRIPT>var shared = 1; function add(n) { return shared += n }</SCRIPT>
<FRAMESET COLS="*,*"><FRAME SRC=left.html NAME=left><FRAME SRC=right.html NAME=right></FRAMESET>`,
      "left.html": `<SCRIPT>var mine = "left's"</SCRIPT><FORM NAME=f><INPUT NAME=t>
<INPUT TYPE=BUTTON VALUE=1 onClick="parent.right.document.g.u.value = parent.add(4)">
<INPUT TYPE=BUTTON VALUE=2 onClick="parent.frames[1].location = 'a.html'">
<INPUT TYPE=BUTTON VALUE=3 onClick="top.right.document.bgColor = 'red'">
<INPUT TYPE=BUTTON VALUE=4 onClick="top.location.href = 'whole.html'">
<INPUT TYPE=BUTTON VALUE=5 onClick="parent.right.location.replace('b.html')">
<INPUT TYPE=BUTTON VALUE=6 onClick="parent.right.focus(); window.open('c.html', 'right')"></FORM>`,
      "right.html": `<BODY BGCOLOR=WHITE><FORM NAME=g><INPUT NAME=u></FORM><SCRIPT>
document.g.u.value = parent.frames.length + ' ' + self.name + ' ' + (top == parent) + ' ' + parent.left.mine</SCRIPT>`,
      "a.html": "<TITLE>A</TITLE>" });
    const page = await open(site), left = frame(page, "left"), right = frame(page, "right");
    quiet(page);
    assert.equal(field(right), "2 right true left's");
    const press = i => { left.click(i); page.timers(); };
    press(1);
    assert.equal(field(right), "5");
    press(3);
    assert.equal(pixel(right, 250, 300), "255,0,0");
    press(2);
    assert.equal(follow(page, site), right);
    assert.equal(right.title, "A");
    press(5);
    let request = only(page);
    assert.deepEqual([request.frame, request.address, request.replaces], [right, `${SITE}b.html`, true]);
    press(4);
    request = only(page);
    assert.deepEqual([request.frame, request.address], [page, `${SITE}whole.html`]);
    press(6);
    request = only(page);
    assert.deepEqual([request.frame, request.address, request.target], [right, `${SITE}c.html`, ""]);
    quiet(page);
  },

  async "a script writes a page into another frame, which going back shows again"() {
    const site = new Site({ "top.html": `<FRAMESET COLS="*,*"><FRAME SRC=left.html NAME=left><FRAME SRC=right.html NAME=right></FRAMESET>`,
      "left.html": `<FORM><INPUT TYPE=BUTTON VALUE=Go onClick="var d = parent.right.document; d.open();
d.write('<TITLE>Written</TITLE><BODY BGCOLOR=LIME><A HREF=x.html>x</A>'); d.close()"></FORM>`,
      "right.html": "<TITLE>Right</TITLE>right" });
    const page = await open(site), left = frame(page, "left"), right = frame(page, "right"), was = page.snapshot();
    left.click(0);
    page.timers();
    assert.equal(right.title, "Written");
    assert.equal(pixel(right, 200, 300), "0,255,0");
    assert.match(right.document().html, /BGCOLOR=LIME/);
    assert.equal(right.document(), right.document());
    find(right, `${SITE}x.html`);
    const now = page.snapshot();
    assert.deepEqual(page.restore(was), []);
    page.timers();
    assert.equal(right.title, "Right");
    assert.deepEqual(page.restore(now), []);
    page.timers();
    assert.equal(right.title, "Written");
    assert.equal(pixel(right, 200, 300), "0,255,0");
    quiet(page);
  },

  async "a script removes the frame that it runs in"() {
    const site = new Site({ ...FRAMES, "deep.html": `<FORM><INPUT TYPE=BUTTON VALUE=Go onClick="
var d = parent.document; d.open(); d.write('<TITLE>Gone</TITLE>gone'); d.close()"></FORM>` });
    const page = await open(site), deep = frame(page, "deep");
    deep.click(0);
    page.timers();
    assert.ok(deep.gone);
    assert.equal(frame(page, "low").title, "Gone");
    quiet(page);
  },

  async "onLoad of a frameset waits for its frames"() {
    const site = new Site({ "top.html": `<SCRIPT>var said = ''</SCRIPT>
<FRAMESET COLS="*,*" onLoad="frames[0].document.f.t.value = said + 'all'"><FRAME SRC=one.html NAME=one><FRAME SRC=two.html NAME=two></FRAMESET>`,
      "one.html": `<BODY onLoad="parent.said += 'one '"><FORM NAME=f><INPUT NAME=t></FORM>`,
      "two.html": `<BODY onLoad="parent.said += 'two '">` }, "two.html");
    const page = await open(site), one = frame(page, "one");
    assert.equal(page.loading, 1);
    assert.equal(field(one), "");
    await site.come(page, "two.html");
    assert.equal(field(one), "one two all");
    assert.equal(page.loading, 0);
    assert.equal(site.asked[0].referer, `${SITE}top.html`);
    assert.equal(site.asked[0].kind, "frame");
  },

  async "a page that is missing, empty, an image or text"() {
    const site = new Site({ "top.html": `<FRAMESET ROWS="*,*,*,*,*" onLoad="frames[4].document.f.t.value = 'loaded'"><FRAME SRC=lost.html NAME=lost>
<FRAME SRC=empty.html NAME=empty><FRAME SRC=ball.gif NAME=image><FRAME SRC=notes.txt NAME=text><FRAME SRC=form.html NAME=form></FRAMESET>`,
      "empty.html": "", "ball.gif": { type: "image/gif", body: String.fromCharCode(...readFileSync(new URL("files/ball.gif", import.meta.url))) },
      "notes.txt": { type: "text/plain", body: "<B>not bold</B>" }, "form.html": "<FORM NAME=f><INPUT NAME=t></FORM>" });
    const page = await open(site);
    assert.equal(field(frame(page, "form")), "loaded");
    assert.equal(frame(page, "image").title, "ball.gif");
    assert.equal(pixel(frame(page, "image"), 8 + 13, 8 + 13), "255,0,0");
  },

  async "a frameset within itself ends"() {
    const site = new Site({ "top.html": "<FRAMESET COLS='*,*'><FRAME SRC=top.html><FRAME SRC=a.html></FRAMESET>", "a.html": "a" });
    const page = await open(site);
    assert.ok(page.all().length < 50, `${page.all().length} frames`);
  },

  async "going back: each frame has what it had"() {
    const site = new Site({ ...FRAMES, "main.html": "<TITLE>Main</TITLE><FORM><INPUT NAME=t></FORM>" + "<P>line".repeat(60) });
    const page = await open(site), main = frame(page, "main"), nav = frame(page, "nav");
    main.type(0, "filled in");
    main.scrolled(0, 300);
    const navDocument = nav.document(), before = page.snapshot();
    click(nav, "a.html");
    follow(page, site);
    const after = page.snapshot();
    assert.deepEqual(page.restore(before), []);
    page.timers();
    assert.equal(main.title, "Main");
    assert.equal(field(main), "filled in");
    assert.deepEqual(main.goal, { x: 0, y: 300 });
    assert.equal(nav.document(), navDocument, "which was left alone");
    page.restore(after);
    page.timers();
    assert.equal(main.title, "A");

    // From another page, so with another Page.
    const asked = site.asked.length, again = await open(site, "top.html", { saved: before });
    assert.equal(field(frame(again, "main")), "filled in");
    assert.deepEqual(frame(again, "main").goal, { x: 0, y: 300 });
    const later = await open(site, "top.html", { saved: after });
    assert.equal(frame(later, "main").title, "A");
    assert.equal(frame(later, "nav").title, nav.title);
    assert.deepEqual(site.asked.slice(asked).map(({ address }) => address).filter(address => !/(inner|deep|nav|main)\.html$/.test(address)), []);
  },

  async "a resize lays out the frames again, with what was in them"() {
    const site = new Site(FRAMES), page = await open(site), nav = frame(page, "nav");
    click(nav, "a.html");
    follow(page, site);
    const wide = await open(site, "top.html", { width: 900, height: 700, saved: page.snapshot() });
    const main = frame(wide, "main");
    assert.equal(main.title, "A");
    assert.equal(frame(wide, "nav").place.width, nav.place.width);
    assert.equal(main.place.width, frame(page, "main").place.width + 260);
    assert.equal(main.place.height, frame(page, "main").place.height + 110);
    assert.equal(main.width, main.place.width);
    assert.equal(wide.all().length, page.all().length);
    quiet(wide);
  },

  async "an edge is dragged"() {
    const site = new Site({ ...FRAMES, "main.html": "<TITLE>Main</TITLE><FORM><INPUT NAME=t></FORM>" });
    const page = await open(site), main = frame(page, "main"), nav = frame(page, "nav");
    main.type(0, "kept");
    page.move(197, 100);
    assert.equal(page.edge, "vertical");
    page.press(197, 100);
    page.move(297, 100);
    assert.equal(page.edge, "vertical", "wherever the mouse is");
    const { width } = nav.place;
    page.release(297, 100);
    page.timers();
    assert.ok(Math.abs(nav.place.width - width - 100) <= 3, `${nav.place.width}`);
    assert.equal(field(main), "kept");
    assert.equal(nav.width, nav.place.width);
    page.move(500, 242);
    assert.equal(page.edge, "horizontal");
    page.press(500, 242);
    page.release(500, 9999);
    page.timers();
    assert.ok(frame(page, "low").place.height >= 10 && main.place.height > 400, "it stops short of the end");
    assert.deepEqual(frame(page, "low").frames.map(({ name }) => name), ["deep", "other"]);
    click(nav, "a.html");
    assert.equal(only(page).frame, main);
    quiet(page);
  },

  async "an edge that may not move"() {
    const page = await open(new Site({ ...FRAMES, "top.html": FRAMES["top.html"].replace("NAME=nav", "NAME=nav NORESIZE") }));
    page.move(197, 100);
    assert.equal(page.edge, null);
    page.press(197, 100);
    page.release(297, 100);
    assert.equal(frame(page, "nav").place.width, 191);
  },

  async "each frame has its own character set"() {
    const form = "<FORM ACTION=x.cgi><INPUT NAME=t VALUE=\"";
    const site = new Site({ "top.html": `<FRAMESET COLS="*,*,*"><FRAME SRC=ru.html NAME=ru><FRAME SRC=el.html NAME=el><FRAME SRC=utf.html NAME=utf></FRAMESET>`,
      "ru.html": { type: "text/html; charset=koi8-r", body: `${form}\xd0\xd2\xc9"></FORM>` },
      "el.html": `<META HTTP-EQUIV=Content-Type CONTENT="text/html; charset=iso-8859-7"><TITLE>\xc1</TITLE>${form}\xe1\xe2"></FORM>`,
      "utf.html": { type: "text/html; charset=utf-8", body: `${form}\xc3\xa9"></FORM>` } });
    const page = await open(site), [ru, el, utf] = page.frames;
    assert.deepEqual([field(ru), field(el), field(utf)], ["при", "αβ", "é"]);
    assert.equal(el.title, "Α");
    assert.deepEqual(page.frames.map(({ charset }) => charset.name), ["koi8-r", "iso-8859-7", "windows-1252"]);
    ru.submit(0);
    page.timers();
    assert.equal(only(page).address, `${SITE}x.cgi?t=%D0%D2%C9`);
    const again = await open(site, "top.html", { width: 800, saved: page.snapshot() });
    assert.deepEqual(again.frames.map(field), ["при", "αβ", "é"]);
    assert.equal(page.charset, charset("windows-1252"));
  },

  async "a page is not affected by what its frame showed before"() {
    const link = `<BODY BGCOLOR=WHITE LINK=BLUE><TABLE WIDTH="100%"><TR><TD WIDTH="20%"><A HREF=x.html>none</A></TD><TD>${"many words ".repeat(20)}</TD></TR></TABLE>`;
    const site = new Site({ ...FRAMES, "main.html": link, "a.html": "<H1>A <A HREF=y.html>heading</A></H1><P>and <I>words</I> <TT>like</TT> this".repeat(200) });
    const page = await open(site), main = frame(page, "main"), before = main.pixels.slice();
    for (let i = 0; i < 5; i++) for (const name of ["a.html", "main.html"]) {
      main.load(makeDocument(site.reply({ address: SITE + name }), site));
      page.timers();
    }
    assert.ok(before.every((value, i) => value === main.pixels[i]));
  },

  async "javascript: and META refresh in a frame"() {
    const site = new Site({ ...FRAMES, "nav.html": `<A HREF="javascript:parent.main.document.title" TARGET=main>t</A>`,
      "main.html": "<TITLE>Main</TITLE><META HTTP-EQUIV=Refresh CONTENT='0; URL=a.html'>" });
    const page = await open(site), nav = frame(page, "nav"), main = frame(page, "main");
    const all = requests(page).filter(([frame]) => frame === main);
    assert.equal(all.length, 1);
    assert.deepEqual([all[0][1].address, all[0][1].replaces], [`${SITE}a.html`, true]);
    const at = find(nav, "javascript:parent.main.document.title");
    nav.press(...at);
    nav.release(...at);
    page.timers();
    assert.match(main.document().html, /<PLAINTEXT>Main/);
    assert.equal(nav.place.documents, 1);
  },
};

for (const [name, test] of Object.entries(tests)) {
  try {
    await test();
    console.log(`ok ${name}`);
  } catch (error) {
    console.log(`FAIL ${name}: ${error.stack}`);
    process.exitCode = 1;
  }
}
