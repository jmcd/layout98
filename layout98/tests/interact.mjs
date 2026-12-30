// usage: node tests/interact.mjs build/wasm/web
// Uses pages as a person would, through web/engine.js: clicks links, fills in
// forms and submits them.  web/view.js, which connects this to a browser's own
// events, is not covered.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const web = resolve(process.argv[2]);
const { loadEngine, encode, decode } = await import(pathToFileURL(`${web}/engine.js`));
const engine = await loadEngine(name => readFileSync(`${web}/${name}`));
const SITE = "http://test/pages/";
const size = { width: 640, height: 480 };
const open = (html, address = `${SITE}test.html`) => engine(encode(html), { ...size, address });
const sample = name => engine(readFileSync(`${web}/pages/${name}`), { ...size, address: SITE + name });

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
