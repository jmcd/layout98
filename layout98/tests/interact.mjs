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

// usage: node tests/interact.mjs build/wasm/web
// Uses pages as a person would, through web/engine.js: clicks links, fills in
// forms and submits them, and sees what scripts make of it.  web/view.js, which
// connects this to a browser's own events, is not covered.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const web = resolve(process.argv[2]);
const { loadEngine } = await import(pathToFileURL(`${web}/engine.js`));
const { charset } = await import(pathToFileURL(`${web}/charset.js`));
const encode = text => charset("windows-1252").encode(text), decode = bytes => charset("windows-1252").decode(bytes);
const engine = await loadEngine(name => readFileSync(`${web}/${name}`));
const SITE = "http://test/pages/";
const size = { width: 640, height: 480 };
// What scripts ask, and the answers they get: OK, or the text already there, unless
// told otherwise.
let asked = [], answer = usual => usual;
const ask = (kind, text, usual) => { asked.push(`${kind}: ${text}`); return answer(usual); };
const open = (html, address = `${SITE}test.html`) => engine(encode(html), { ...size, address, ask });
const sample = name => engine(readFileSync(`${web}/pages/${name}`), { ...size, address: SITE + name, ask });

// A point on the link to an address, found by moving the mouse over the page.
function find(page, address) {
  for (let y = 2; y < page.height; y += 5)
    for (let x = 2; x < page.width; x += 8)
      if (page.move(x, y) === address) return [x, y];
  assert.fail(`no link to ${address}`);
}
function click(page, address) {
  const at = find(page, address);
  page.press(...at);
  page.release(...at);
  return page.request();
}
const pixel = (page, x, y) => [...page.pixels.subarray((y * page.width + x) * 4).subarray(0, 3)].join();
function has(page, { x, y, width, height }, colour) {
  for (let row = y; row < y + height; row++)
    for (let column = x; column < x + width; column++)
      if (pixel(page, column, row) === colour) return true;
  return false;
}
const named = (page, name) => page.controls().findIndex(control => control.name === name);
const button = (page, text) => page.controls().findIndex(control => control.text === text);
const value = (page, name) => page.controls()[named(page, name)].text;
const sleep = ms => new Promise(done => setTimeout(done, ms));
const body = request => decode(request.body);

const tests = {
  async "a link is followed, relative to its page"() {
    const page = await sample("index.html");
    const request = click(page, `${SITE}shop/order.html`);
    assert.equal(request.address, `${SITE}shop/order.html`);
    assert.equal(request.method, "GET");
    assert.equal(request.isForm, false);
    assert.equal(page.request(), null, "a request is given once");
    const next = await sample("shop/order.html");
    assert.equal(next.title, "Order form");
    assert.equal(click(next, `${SITE}index.html`).address, `${SITE}index.html`);
  },

  async "a link lights up while pressed, and dragging off it follows nothing"() {
    const page = await open('<BODY ALINK="#FF0000"><P><A HREF="a.html">A link</A>');
    const [x, y] = find(page, `${SITE}a.html`);
    page.changed();
    page.press(x, y);
    const lit = page.changed();
    assert.ok(lit && lit.width < 100 && lit.height < 40, "only the link is painted again");
    assert.ok(has(page, lit, "255,0,0"));
    page.move(600, 400);
    assert.ok(!has(page, page.changed(), "255,0,0"));
    page.release(600, 400);
    assert.equal(page.request(), null);
    page.press(600, 400);
    page.release(x, y);
    assert.equal(page.request(), null, "nor does dragging onto it");
  },

  async "#anchors are found"() {
    const page = await sample("history.html"), here = `${SITE}history.html`;
    assert.deepEqual(page.locate(`${here}#top`).y < 40, true);
    const tables = page.locate(`${here}#tables`).y, mozilla = page.locate(`${here}#mozilla`).y;
    assert.ok(0 < tables && tables < mozilla && mozilla < page.height);
    assert.deepEqual(page.locate(`${here}#nowhere`), { x: 0, y: 0 });
    assert.equal(page.locate(`${SITE}index.html#top`), null);
    assert.equal(click(page, `${here}#mozilla`).address, `${here}#mozilla`);
  },

  async "links work in tables, coloured cells and layers"() {
    const page = await open(`<TABLE BORDER=1><TR><TD BGCOLOR="#99CCFF"><A HREF="cell.html">cell</A></TABLE>
<LAYER LEFT=300 TOP=200 WIDTH=150><A HREF="layer.html">layer</A></LAYER>
<P>text <ILAYER LEFT=20 TOP=10><A HREF="ilayer.html">inline</A></ILAYER>`);
    for (const name of ["cell", "layer", "ilayer"])
      assert.equal(click(page, `${SITE}${name}.html`).address, `${SITE}${name}.html`);
    const [x, y] = find(page, `${SITE}layer.html`);
    assert.ok(x >= 300 && y >= 200);
  },

  async "a link in a cell that is laid out twice is underlined, not overlined"() {
    const page = await open(`<BODY BGCOLOR=WHITE LINK=BLUE><TABLE WIDTH="100%"><TR><TD WIDTH="20%"><A HREF="a.html">none</A></TD>
<TD>${"many words ".repeat(30)}</TD></TR></TABLE>`);
    const [x, y] = find(page, `${SITE}a.html`), rows = [];
    for (let row = y - 5; row < y + 25; row++)
      if ([4, 8, 12, 16, 20].every(dx => pixel(page, x + dx, row) === "0,0,255")) rows.push(row - y);
    assert.equal(rows.length, 1);
    assert.ok(rows[0] > 8, `${rows}`);
  },

  async "a link's target, and maps on either side"() {
    const page = await open(`<A HREF="t.html" TARGET=side>t</A><BR>
<MAP NAME=m><AREA SHAPE=RECT COORDS="0,0,50,50" HREF="left.html"><AREA SHAPE=RECT COORDS="50,0,100,50" HREF="right.html"></MAP>
<IMG SRC=x.gif WIDTH=100 HEIGHT=50 BORDER=0 USEMAP="#m"><P>
<A HREF="/cgi-bin/map"><IMG SRC=x.gif WIDTH=100 HEIGHT=50 BORDER=0 ISMAP></A>`);
    assert.equal(click(page, `${SITE}t.html`).target, "side");
    const left = find(page, `${SITE}left.html`), right = find(page, `${SITE}right.html`);
    assert.ok(left[0] < right[0]);
    assert.match(click(page, "http://test/cgi-bin/map").address, /^http:\/\/test\/cgi-bin\/map\?\d+,\d+$/);
  },

  async "a form is filled in and submitted"() {
    const page = await sample("shop/order.html");
    page.changed();
    page.type(named(page, "name"), "Ada & Co é");
    const dirty = page.changed();
    assert.ok(dirty.height < 50, "only the field is painted again");
    assert.ok(has(page, { x: dirty.x + 8, y: dirty.y + 8, width: 80, height: 16 }, "0,0,0"));
    const controls = page.controls(), media = controls.flatMap((c, i) => c.name === "media" ? [i] : []);
    page.click(media[2]);
    assert.deepEqual(media.map(i => page.controls()[i].on), [0, 0, 1], "one radio button is on");
    page.click(named(page, "manual"));
    page.click(named(page, "news"));
    [true, false, false].forEach((on, k) => page.choose(named(page, "product"), k, on));
    page.choose(named(page, "platform"), 0, true);
    page.type(named(page, "address"), "one\ntwo");
    page.click(button(page, "Send order"));
    const request = page.request();
    assert.equal(request.isForm, true);
    assert.equal(request.method, "POST");
    assert.equal(request.address, "http://test/cgi-bin/order?ignored");
    assert.equal(body(request), "name=Ada+%26+Co+%E9&password=&product=nav&media=net&news=yes" +
      "&platform=AIX&platform=Linux&address=one%0D%0Atwo&go=Send+order");
    assert.match(request.headers, new RegExp(`Content-length: ${request.body.length}\r\n`));

    // What Back and resizing do.
    const again = await sample("shop/order.html");
    again.fill(page.filled());
    again.click(button(again, "Send order"));
    assert.equal(body(again.request()), body(request));
    again.click(button(again, "Start again"));
    assert.equal(again.request(), null);
    again.click(button(again, "Send order"));
    assert.equal(body(again.request()), "name=&password=&product=com&media=cd&manual=on&platform=Linux" +
      "&address=501+E.+Middlefield+Road%0D%0AMountain+View&go=Send+order");
  },

  async "Return submits a form's only text field"() {
    const page = await sample("search.html"), q = named(page, "q");
    assert.equal(page.controls()[q].submits, 1);
    page.type(q, "100% net");
    page.submit(q);
    const request = page.request();
    assert.equal(request.address, "http://test/cgi-bin/search?lang=en&q=100%25+net");
    assert.equal(request.method, "GET");
    assert.equal(request.body.length, 0);
    const order = await sample("shop/order.html");
    assert.equal(order.controls()[named(order, "name")].submits, 0, "a password is a second field");
  },

  async "a file is sent with its contents"() {
    const page = await sample("shop/order.html"), bytes = Uint8Array.of(0, 255, 13, 10, 65);
    page.attach(named(page, "upload"), "a/b.bin", bytes);
    page.click(button(page, "Upload"));
    const request = page.request(), raw = Buffer.from(request.body).toString("latin1");
    const [, boundary] = raw.match(/boundary=(\S+)/), [, length] = raw.match(/Content-Length: (\d+)/);
    const content = raw.slice(raw.indexOf("\r\n\r\n") + 4);
    assert.ok(content.includes('name="upload"; filename="a_b.bin"\r\n\r\n\0\xff\r\nA\r\n'));
    assert.ok(content.endsWith(`--${boundary}--\r\n`));
    assert.equal(content.length, Number(length));
  },

  async "hard wrapping, image buttons and controls without names"() {
    const page = await open(`<FORM ACTION=go><TEXTAREA NAME=t COLS=10 WRAP=HARD>aaaa bbbb cccc</TEXTAREA>
<INPUT TYPE=IMAGE SRC=x.gif NAME=i WIDTH=50 HEIGHT=40><INPUT TYPE=RADIO><INPUT TYPE=CHECKBOX></FORM>`);
    const [radio, box] = ["radio", "checkbox"].map(type => page.controls().findIndex(c => c.type === type));
    page.click(radio);
    page.click(box);
    assert.deepEqual([radio, box].map(i => page.controls()[i].on), [1, 1]);
    page.click(box);
    assert.equal(page.controls()[box].on, 0);
    const request = click(page, "");
    assert.equal(request.isForm, true);
    assert.match(request.address, /^http:\/\/test\/pages\/go\?t=aaaa\+bbbb%0D%0Acccc&(\w*\.)?x=\d+&(\w*\.)?y=\d+$/);
  },

  async "document.write, and scripts that run while a page loads"() {
    const page = await sample("scripts.html");
    assert.deepEqual(page.messages, []);
    assert.equal(value(page, "time"), "1", "onLoad ran");
    const written = await open(`<BODY BGCOLOR=WHITE><SCRIPT>
document.write("<TABLE BGCOLOR=RED WIDTH=100 HEIGHT=50><TR><TD><SCRIPT>document.write('nested')<\\/SCRIPT></TABLE>");
</SCRIPT><NOSCRIPT><A HREF="no.html">no scripts</A></NOSCRIPT>`);
    assert.deepEqual(written.messages, []);
    assert.equal(pixel(written, 100, 30), "255,0,0");
    assert.throws(() => find(written, `${SITE}no.html`), "NOSCRIPT is hidden");
  },

  async "document.title"() {
    const page = await open(`<TITLE>The title</TITLE><FORM NAME=f><INPUT NAME=t></FORM><SCRIPT>document.f.t.value = document.title</SCRIPT>`);
    assert.equal(value(page, "t"), "The title");
  },

  async "onClick on a button, which a script changes"() {
    const page = await sample("scripts.html"), i = button(page, "Press me several times");
    page.changed();
    page.click(i);
    assert.equal(page.controls()[i].text, "Pressed 1 time");
    assert.ok(page.changed().height < 60, "only the button is painted again");
    page.click(i);
    assert.equal(page.controls()[i].text, "Pressed 2 times");
  },

  async "onMouseOver and onMouseOut set the status line"() {
    const page = await sample("scripts.html");
    const [x, y] = find(page, `${SITE}index.html`);
    assert.equal(page.status, "The script says hello");
    page.move(x + 1, y);
    assert.equal(page.status, "The script says hello");
    page.move(0, 0);
    assert.equal(page.status, "");
    const plain = await open(`<A HREF="a.html">plain</A>
<SCRIPT>defaultStatus = "usual"; document.onmouseover = null</SCRIPT>`);
    assert.equal(plain.status, "usual");
    find(plain, `${SITE}a.html`);
    assert.equal(plain.status, `${SITE}a.html`, "without a script, the address");
    plain.move(500, 400);
    assert.equal(plain.status, "usual");
  },

  async "onClick on a link can refuse, or change where it goes"() {
    const page = await open(`<A HREF="no.html" onClick="return false">no</A><BR>
<A HREF="old.html" onClick="this.href = 'new.html'">new</A><BR>
<A HREF="javascript:document.f.t.value = 'ran'; void 0">run</A><BR>
<A HREF="yes.html" onClick="return confirm('Sure?')">ask</A><FORM NAME=f><INPUT NAME=t></FORM>`);
    assert.equal(click(page, `${SITE}no.html`), null);
    assert.equal(click(page, `${SITE}old.html`).address, `${SITE}new.html`);
    assert.equal(click(page, "javascript:document.f.t.value = 'ran'; void 0"), null);
    assert.equal(value(page, "t"), "ran");
    answer = () => null;
    assert.equal(click(page, `${SITE}yes.html`), null);
    answer = usual => usual;
    assert.equal(click(page, `${SITE}yes.html`).address, `${SITE}yes.html`);
    assert.deepEqual(asked, ["confirm: Sure?", "confirm: Sure?"]);
  },

  async "onSubmit checks a form, and can cancel"() {
    const page = await sample("scripts.html"), email = named(page, "email");
    page.submit(email);
    assert.equal(page.request(), null);
    assert.deepEqual(page.wanted(), { control: email, what: "select" });
    assert.equal(page.wanted(), null, "once");
    page.type(email, "ada@example.com");
    answer = () => null;
    page.click(button(page, "Subscribe"));
    assert.equal(page.request(), null);
    answer = usual => usual;
    page.click(button(page, "Subscribe"));
    const request = page.request();
    assert.equal(request.address, "http://test/cgi-bin/subscribe");
    assert.equal(body(request), "email=ada@example.com");
    assert.deepEqual(asked, ["alert: That is not an e-mail address: nobody",
      "confirm: Send it to ada@example.com?", "confirm: Send it to ada@example.com?"]);
  },

  async "scripts read a form and change it"() {
    const page = await sample("scripts.html"), total = () => value(page, "total");
    page.type(named(page, "disks"), "12");
    assert.equal(total(), "$3", "onChange waits");
    page.blur(named(page, "disks"));
    assert.equal(total(), "$12");
    page.choose(named(page, "size"), 0, false);
    page.choose(named(page, "size"), 1, true);
    page.chosen(named(page, "size"));
    assert.equal(total(), "$60");
    page.click(named(page, "rush"));
    assert.equal(total(), "$120");
    page.click(named(page, "rush"));
    assert.equal(total(), "$60");

    const all = await open(`<FORM NAME=f><INPUT NAME=t VALUE=a><TEXTAREA NAME=a>b</TEXTAREA>
<INPUT TYPE=CHECKBOX NAME=c><INPUT TYPE=RADIO NAME=r CHECKED><INPUT TYPE=RADIO NAME=r>
<SELECT NAME=s><OPTION>one<OPTION>two</SELECT><INPUT TYPE=HIDDEN NAME=h VALUE=0>
<INPUT TYPE=BUTTON VALUE=Go onClick="var f = this.form; f.t.value += '1'; f.a.value = 'x\\ny';
f.c.checked = true; f.r[1].checked = true; f.s.options[2] = new Option('three', 3, false, true); f.h.value = 'hid'">
<INPUT TYPE=RESET><INPUT TYPE=SUBMIT></FORM>`);
    all.type(named(all, "t"), "typed");
    const version = all.controlsVersion;
    all.click(button(all, "Go"));
    assert.equal(value(all, "t"), "typed1");
    assert.equal(value(all, "a").replace(/\r/g, ""), "x\ny");
    const controls = all.controls();
    assert.deepEqual(controls.filter(c => c.type === "radio").map(c => c.on), [0, 1]);
    assert.equal(controls[named(all, "c")].on, 1);
    assert.deepEqual(controls[named(all, "s")].options.map(o => o.text + +o.on), ["one0", "two0", "three1"]);
    assert.notEqual(all.controlsVersion, version);
    all.click(all.controls().findIndex(c => c.type === "submit"));
    assert.equal(new URL(all.request().address).search, "?t=typed1&a=x%0D%0Ay&c=on&r=on&s=3&h=hid");
  },

  async "a checkbox or radio button springs back if onClick refuses"() {
    const page = await open(`<FORM><INPUT TYPE=CHECKBOX onClick="return false">
<INPUT TYPE=RADIO NAME=r CHECKED><INPUT TYPE=RADIO NAME=r onClick="return false"></FORM>`);
    page.click(0);
    page.click(2);
    assert.deepEqual(page.controls().map(c => c.on), [0, 1, 0]);
  },

  async "onFocus, onBlur, onReset, onSelect and keys"() {
    const page = await open(`<FORM NAME=f onReset="return confirm('Reset?')"><INPUT NAME=log SIZE=50>
<INPUT NAME=t onFocus="add('focus')" onBlur="add('blur')" onChange="add('change')" onSelect="add('select')"
onKeyDown="add('down' + event.which); return event.which != 120" onKeyPress="add('press')" onKeyUp="add('up')">
<INPUT TYPE=RESET></FORM><SCRIPT>function add(s) { document.f.log.value += s + " "; }
document.captureEvents(Event.KEYPRESS);
document.onkeypress = function (e) { if (e.which == 63) add("help" + (e.modifiers & Event.SHIFT_MASK)); return routeEvent(e); }</SCRIPT>`);
    const t = named(page, "t"), code = c => c.charCodeAt(0);
    page.focus(t);
    assert.equal(page.key(t, "down", code("a")) && page.key(t, "press", code("a")), true);
    page.type(t, "a");
    page.key(t, "up", code("a"));
    assert.equal(page.key(t, "down", code("x")), false);
    page.selected(t);
    page.blur(t);
    page.key(-1, "press", code("?"), 4);
    assert.equal(value(page, "log"), "focus down97 press up down120 select change blur help4 ");
    answer = () => null;
    page.click(2);
    assert.equal(value(page, "t"), "a");
    answer = usual => usual;
    page.click(2);
    assert.equal(value(page, "t"), "");
  },

  async "setTimeout and setInterval keep real time"() {
    const page = await open(`<FORM NAME=f><INPUT NAME=t VALUE=0></FORM><SCRIPT>
var n = 0, id = setInterval("document.f.t.value = ++n; if (n == 3) clearInterval(id)", 40);
var dropped = setTimeout("alert('dropped')", 50); clearTimeout(dropped);</SCRIPT>`);
    page.changed();
    let wait = page.timers();
    assert.ok(wait > 0 && wait <= 40, `${wait}`);
    assert.equal(value(page, "t"), "0");
    const from = performance.now();
    while (wait >= 0) { await sleep(wait); wait = page.timers(); }
    assert.ok(performance.now() - from > 80);
    assert.equal(value(page, "t"), "3");
    assert.ok(page.changed().height < 60);
    assert.deepEqual(asked, []);
  },

  async "dialogs"() {
    answer = usual => usual === "Bob" ? "Zoé" : null;
    const page = await open(`<FORM NAME=f><INPUT NAME=t></FORM>
<SCRIPT>document.f.t.value = prompt("Name?", "Bob") + confirm("Sure?") + prompt("Again?", "");</SCRIPT>`);
    assert.equal(value(page, "t"), "Zoéfalsenull");
    assert.deepEqual(asked, ["prompt: Name?", "confirm: Sure?", "prompt: Again?"]);
  },

  async "scripts load pages, go back, and scroll"() {
    const page = await open(`<FORM><INPUT TYPE=BUTTON VALUE=a onClick="location.href = 'next.html'">
<INPUT TYPE=BUTTON VALUE=b onClick="history.back()"><INPUT TYPE=BUTTON VALUE=c onClick="history.go(-2)">
<INPUT TYPE=BUTTON VALUE=d onClick="scrollTo(0, 300)"><INPUT TYPE=BUTTON VALUE=e onClick="scrollBy(5, 10)">
<INPUT TYPE=BUTTON VALUE=f onClick="window.open('new.html', 'other')">
<INPUT TYPE=BUTTON VALUE=h onClick="location.replace('next.html')">
<INPUT TYPE=BUTTON VALUE=g onClick="this.form.submit()"></FORM><SPACER TYPE=VERTICAL SIZE=2000>`);
    const press = text => page.click(button(page, text));
    press("a");
    const next = page.request();
    assert.deepEqual([next.address, next.replaces], [`${SITE}next.html`, false]);
    press("h");
    assert.equal(page.request().replaces, true);
    press("b");
    assert.equal(page.go(), -1);
    assert.equal(page.go(), 0);
    press("c");
    assert.equal(page.go(), -2);
    assert.equal(page.scrollTo(), null);
    press("d");
    assert.deepEqual(page.scrollTo(), { x: 0, y: 300 });
    page.scrolled(0, 400);
    press("e");
    assert.deepEqual(page.scrollTo(), { x: 5, y: 410 });
    press("d");
    page.scrolled(0, 7);
    assert.deepEqual(page.scrollTo(), { x: 0, y: 300 }, "not yet done, so not forgotten");
    press("f");
    const { address, target } = page.request();
    assert.deepEqual({ address, target }, { address: `${SITE}new.html`, target: "other" });
    press("g");
    assert.equal(page.request().isForm, true);
    assert.deepEqual(page.messages, []);
  },

  async "a script replaces the document"() {
    const page = await open(`<TITLE>Old</TITLE><FORM><INPUT TYPE=BUTTON VALUE=Go onClick="fill()"></FORM>
<SCRIPT>function fill() { document.open(); document.write("<TITLE>New</TITLE><BODY BGCOLOR=RED>",
"<A HREF=a.html>a</A><SPACER TYPE=VERTICAL SIZE=2000><FORM NAME=g><INPUT NAME=n VALUE=v></FORM>"); document.close(); }</SCRIPT>`);
    const { height } = page, version = page.controlsVersion;
    page.changed();
    page.click(0);
    assert.deepEqual(page.messages, []);
    assert.equal(page.title, "New");
    assert.ok(page.height > height + 1000);
    assert.notEqual(page.controlsVersion, version);
    assert.equal(value(page, "n"), "v");
    assert.deepEqual(page.changed(), { x: 0, y: 0, width: page.width, height: page.height });
    assert.equal(pixel(page, 600, 300), "255,0,0");
    assert.equal(click(page, `${SITE}a.html`).address, `${SITE}a.html`);
  },

  async "scripts move, hide and rewrite layers"() {
    const page = await open(`<BODY BGCOLOR=WHITE><LAYER NAME=box LEFT=10 TOP=10 WIDTH=50 HEIGHT=50 BGCOLOR=RED></LAYER>
<LAYER TOP=200><FORM><INPUT TYPE=BUTTON VALUE=Move onClick="window.document.box.moveTo(300, 10)">
<INPUT TYPE=BUTTON VALUE=Hide onClick="window.document.box.visibility = 'hide'"></FORM></LAYER>`);
    const press = text => page.click(button(page, text));
    assert.equal(pixel(page, 30, 30), "255,0,0");
    press("Move");
    assert.equal(pixel(page, 30, 30), "255,255,255");
    assert.equal(pixel(page, 320, 30), "255,0,0");
    press("Hide");
    assert.equal(pixel(page, 320, 30), "255,255,255");
    assert.deepEqual(page.messages, []);
  },

  async "a script makes a layer, and writes in one"() {
    const page = await open(`<BODY BGCOLOR=WHITE onLoad="make()"><LAYER NAME=old TOP=100 WIDTH=100>old</LAYER><SCRIPT>
function make() {
  var made = new Layer(100);
  made.document.write("<TABLE BGCOLOR=RED WIDTH=80 HEIGHT=40><TR><TD>made</TABLE>");
  made.document.close();
  made.moveTo(300, 10);
  made.visibility = "show";
  var old = document.old.document;
  old.write("<A HREF=new.html>new</A>");
  old.close();
}</SCRIPT>`);
    assert.deepEqual(page.messages, []);
    assert.ok(has(page, { x: 300, y: 10, width: 60, height: 30 }, "255,0,0"));
    assert.ok(find(page, `${SITE}new.html`)[1] >= 100);
  },

  async "a javascript: address with a value replaces the document"() {
    const page = await open(`<A HREF="javascript:'<TITLE>Made</TITLE><H1>made</H1>'">go</A>`);
    assert.equal(click(page, "javascript:'<TITLE>Made</TITLE><H1>made</H1>'"), null);
    assert.equal(page.title, "Made");
  },

  async "blinking text blinks"() {
    const page = await open("<BODY BGCOLOR=WHITE TEXT=BLACK><H1><BLINK>Blink</BLINK></H1>");
    const seen = new Set();
    for (let i = 0; i < 4; i++) {
      seen.add(has(page, { x: 8, y: 8, width: 80, height: 40 }, "0,0,0"));
      await sleep(Math.max(0, page.timers()));
      page.timers();
    }
    assert.equal(seen.size, 2);
  },

  async "style sheets in CSS and JavaScript"() {
    for (const [name, back, note] of [["styles.html", "255,255,240", "255,255,153"],
      ["jsstyles.html", "240,240,255", "204,255,204"]]) {
      const page = await sample(name);
      assert.deepEqual(page.messages, []);
      assert.equal(pixel(page, 600, 460), back);
      assert.ok(has(page, { x: 40, y: 120, width: 400, height: 140 }, note));
    }
  },

  async "the small Web of 1998 has no script errors, and leads back to the start"() {
    for (const name of ["directory", "portal", "news", "shop", "homepage", "product", "search"]) {
      const page = await sample(`web98/${name}.html`);
      assert.deepEqual(page.messages, [], name);
      find(page, `${SITE}index.html`);
    }
  },

  async "the White House's pages of 1998 lead to each other, and back to the start"() {
    const page = await sample("africa/index.html");
    assert.deepEqual(page.messages, []);
    for (const name of ["today", "itinerary", "photo", "ghana"]) find(page, `${SITE}africa/${name}.html`);
    find(page, `${SITE}index.html`);
    for (const name of ["today", "itinerary", "photo", "ghana", "uganda", "rwanda", "south", "botswana", "senegal"]) {
      const html = readFileSync(`${web}/pages/africa/${name}.html`, "latin1");
      assert.doesNotMatch(html, /googletagmanager|menufloat/);
      assert.deepEqual((await sample(`africa/${name}.html`)).messages, [], name);
      for (const [, file] of html.matchAll(/(?:src|href)="?([\w-]+\.\w+)/gi)) readFileSync(`${web}/pages/africa/${file}`);
    }
  },

  async "the small Web's directory searches by a script that reads the address"() {
    const form = await sample("web98/directory.html");
    form.type(named(form, "q"), "lighthouses");
    form.submit(named(form, "q"));
    const { address } = form.request();
    assert.equal(address, `${SITE}web98/search.html?q=lighthouses`);
    const html = readFileSync(`${web}/pages/web98/search.html`), results = q => engine(html, { ...size, address: q, ask });
    const page = await results(address);
    assert.equal(value(page, "q"), "lighthouses");
    find(page, `${SITE}web98/homepage.html`);
    const odd = await results(`${SITE}web98/search.html?q=%22%3E%3CB%3E+x`);
    assert.equal(value(odd, "q"), '"><B> x');
    find(odd, `${SITE}web98/search.html?q=books`);
  },

  async "the small Web's shop adds up, and its guest book can be signed"() {
    const shop = await sample("web98/shop.html");
    assert.equal(value(shop, "total"), "$30.97");
    shop.type(named(shop, "soup"), "2");
    shop.click(button(shop, "Place your order"));
    assert.equal(value(shop, "total"), "$62.47");
    assert.match(asked.join(), /That would be \$62\.47/);
    assert.equal(shop.request(), null);
    const home = await sample("web98/homepage.html");
    home.click(button(home, "Sign!"));
    assert.match(value(home, "book"), /\nA visitor: Great page!$/);
  },

  async "a script's mistake is reported, and the page goes on"() {
    const page = await open(`<SCRIPT>missing.thing = 1</SCRIPT><A HREF="a.html">after</A>
<FORM><INPUT TYPE=BUTTON VALUE=Go onClick="nor.that()"></FORM><SCRIPT>if (</SCRIPT>`);
    assert.match(page.messages.splice(0).join("\n"), /missing is not defined[^]*syntax error/);
    find(page, `${SITE}a.html`);
    page.click(0);
    assert.match(page.messages.join("\n"), /nor is not defined/);
  },
};

for (const [name, test] of Object.entries(tests)) {
  asked = [];
  answer = usual => usual;
  try {
    await test();
    console.log(`ok ${name}`);
  } catch (error) {
    console.log(`FAIL ${name}: ${error.stack}`);
    process.exitCode = 1;
  }
}
