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

// usage: node tests/loading.mjs build/wasm/web
// Pages whose files arrive one at a time, and web/loader.js and web/charset.js,
// which bring them.  serve.py, on the other end, has tests/proxy.py.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const web = resolve(process.argv[2]);
const load = name => import(pathToFileURL(`${web}/${name}`));
const { loadEngine } = await load("engine.js");
const { Files } = await load("loader.js");
const { charset, read } = await load("charset.js");
const engine = await loadEngine(name => readFileSync(`${web}/${name}`));
const SITE = "http://test/";
const bytes = text => Uint8Array.from(text, c => c.charCodeAt(0));
const picture = name => new Uint8Array(readFileSync(new URL(`files/${name}`, import.meta.url)));
const sleep = ms => new Promise(done => setTimeout(done, ms));

// Holds back every file until the test says, or a script cannot wait.
class Held {
  asked = [];
  now = [];
  #give = new Map();
  constructor(web) { this.web = web; }
  #reply({ address }) {
    const found = this.web[address.replace(SITE, "")];
    return { status: found === undefined ? 404 : 200, type: "",
      bytes: typeof found === "string" ? bytes(found) : found ?? new Uint8Array(0) };
  }
  ready() { return null; }
  fetch(request) {
    this.asked.push(request);
    return new Promise(done => this.#give.set(request.address, () => done(this.#reply(request))));
  }
  fetchNow(request) { this.now.push(request.address); return this.#reply(request); }
  // Let these come, and the page take them in.
  async come(page, ...names) {
    const heard = new Promise(done => { page.onFiles = done; });
    names.forEach(name => this.#give.get(SITE + name)());
    await heard;
    page.timers();
  }
}
const open = (html, files, options = {}) => engine(typeof html === "string" ? bytes(html) : html,
  { width: 640, height: 480, address: `${SITE}page.html`, ask: (kind, text) => { said.push(text); return ""; },
    files, ...options });
let said = [];
const pixel = (page, x, y) => [...page.pixels.subarray((y * page.width + x) * 4).subarray(0, 3)].join();
const field = page => page.controls()[0].text;

const tests = {
  async "layout waits for a script, and goes on"() {
    const files = new Held({ "a.js": "var a = 1; document.write('<A HREF=x.html>written</A>')" });
    const page = await open(`<BODY BGCOLOR=RED><SCRIPT SRC=a.js></SCRIPT><FORM NAME=f><INPUT NAME=t></FORM>
<SCRIPT>document.f.t.value = a + 1</SCRIPT>`, files);
    assert.equal(page.loading, 1);
    assert.equal(page.controls().length, 0);
    assert.deepEqual(files.asked, [{ address: `${SITE}a.js`, kind: "script", referer: `${SITE}page.html` }]);
    await files.come(page, "a.js");
    assert.equal(page.loading, 0);
    assert.equal(field(page), "2");
    assert.equal(page.move(12, 15), `${SITE}x.html`);
    assert.deepEqual([page.messages, files.now], [[], []]);
  },

  async "one that is missing is passed over"() {
    const files = new Held({});
    const page = await open("<LINK REL=STYLESHEET HREF=no.css><SCRIPT SRC=no.js></SCRIPT><FORM><INPUT VALUE=on></FORM>", files);
    await files.come(page, "no.css");
    await files.come(page, "no.js");
    assert.equal(field(page), "on");
  },

  async "onLoad waits for the last picture"() {
    const files = new Held({ "a.gif": picture("ball.gif"), "b.jpg": picture("photo.jpg") });
    const page = await open(`<BODY onLoad="document.f.t.value = 'loaded'"><IMG SRC=a.gif WIDTH=32 HEIGHT=32>
<IMG SRC=b.jpg WIDTH=48 HEIGHT=40><FORM NAME=f><INPUT NAME=t></FORM>`, files);
    assert.equal(files.asked.length, 2);
    await files.come(page, "b.jpg");
    assert.equal(field(page), "");
    await files.come(page, "a.gif");
    assert.equal(field(page), "loaded");
  },

  async "onLoad and onError of a picture"() {
    const files = new Held({ "a.gif": picture("ball.gif") });
    const page = await open(`<FORM NAME=f><INPUT NAME=t></FORM><IMG SRC=a.gif WIDTH=9 HEIGHT=9 onLoad="document.f.t.value += 'load '">
<IMG SRC=no.gif WIDTH=9 HEIGHT=9 onError="document.f.t.value += 'error '">`, files);
    await files.come(page, "a.gif");
    await files.come(page, "no.gif");
    assert.equal(field(page), "load error ");
  },

  async "a picture without a size holds up what follows, then shows"() {
    const files = new Held({ "ball.gif": picture("ball.gif") });
    const page = await open("<BODY BGCOLOR=WHITE><IMG SRC=ball.gif HSPACE=0><FORM><INPUT></FORM>", files);
    assert.equal(page.controls().length, 0);
    page.changed();
    await files.come(page, "ball.gif");
    assert.equal(page.controls().length, 1);
    assert.equal(pixel(page, 8 + 13, 8 + 13), "255,0,0");
    assert.ok(page.changed());
  },

  async "a script that needs an answer has its file fetched at once"() {
    const files = new Held({ "p.jpg": picture("photo.jpg"), "slow.gif": picture("ball.gif") });
    const page = await open(`<IMG SRC=slow.gif WIDTH=9 HEIGHT=9><FORM NAME=f><INPUT NAME=t></FORM><SCRIPT>
document.write("<IMG SRC=p.jpg>"); document.f.t.value = document.images[1].width;</SCRIPT>`, files);
    assert.equal(field(page), "48");
    assert.deepEqual(files.now, [`${SITE}p.jpg`], "and only that");
    await files.come(page, "slow.gif");
    assert.equal(page.loading, 0);
  },

  async "files come while a script replaces the page, or after"() {
    const files = new Held({ "a.gif": picture("ball.gif"), "b.gif": picture("ball.gif"), "c.gif": picture("loop.gif") });
    const page = await open(`<IMG SRC=a.gif WIDTH=32 HEIGHT=32><IMG SRC=c.gif WIDTH=32 HEIGHT=32>
<FORM><INPUT TYPE=BUTTON VALUE=Go onClick="
document.open(); document.write('<BODY BGCOLOR=WHITE><IMG SRC=b.gif WIDTH=32 HEIGHT=32>'); document.close()"></FORM>`, files);
    await files.come(page, "c.gif");
    page.click(0);
    page.timers();
    await files.come(page, "a.gif", "b.gif");
    assert.equal(page.loading, 0);
    assert.equal(pixel(page, 8 + 13, 8 + 13), "255,0,0");
    assert.deepEqual(page.messages, []);
  },

  async "a script changes a picture"() {
    const files = new Held({ "a.gif": picture("ball.gif"), "b.png": picture("rgb.png") });
    const page = await open(`<BODY BGCOLOR=WHITE><IMG SRC=a.gif WIDTH=32 HEIGHT=32>
<FORM><INPUT TYPE=BUTTON VALUE=Go onClick="document.images[0].src = 'b.png'"></FORM>`, files);
    await files.come(page, "a.gif");
    const before = pixel(page, 10, 10);
    page.click(0);
    page.timers();
    assert.equal(page.loading, 1);
    await files.come(page, "b.png");
    assert.notEqual(pixel(page, 10, 10), before);
  },

  async "an animation moves, and starts again without being fetched"() {
    const files = new Held({ "loop.gif": picture("loop.gif") });
    const page = await open("<BODY BGCOLOR=WHITE><IMG SRC=loop.gif>", files);
    await files.come(page, "loop.gif");
    const seen = [];
    for (let i = 0; i < 60 && seen.length < 5; i++) {
      const now = page.pixels.slice(0, page.width * 48 * 4).join();
      if (now !== seen.at(-1)) seen.push(now);
      const wait = page.timers();
      assert.ok(wait >= 0, "it goes on");
      await sleep(Math.min(wait + 1, 200));
    }
    assert.equal(seen.length, 5);
    assert.ok(new Set(seen).size < 5, "the same again");
    assert.equal(files.asked.length, 1);
  },

  async "what was filled in reaches fields that come later"() {
    const web = { "a.js": "" }, html = "<FORM><INPUT NAME=a></FORM><SCRIPT SRC=a.js></SCRIPT><FORM><INPUT NAME=b></FORM>";
    const files = new Held(web), page = await open(html, files);
    await files.come(page, "a.js");
    page.type(0, "one");
    page.type(1, "two");
    const slow = new Held(web), again = await open(html, slow);
    again.fill(page.filled());
    assert.deepEqual(again.controls().map(c => c.text), ["one"]);
    const third = await open(html, slow);		// a resize meanwhile
    third.fill(again.filled());
    await slow.come(third, "a.js");
    assert.deepEqual(third.controls().map(c => c.text), ["one", "two"]);
  },

  async "a layer's file, and one in the page's character set"() {
    const files = new Held({ "in.html": "<FORM><INPUT VALUE=in></FORM>", "a.js": "var a = '\xc1'" });
    const page = await open("<LAYER SRC=in.html TOP=200></LAYER><SCRIPT SRC=a.js></SCRIPT><FORM NAME=f><INPUT NAME=t></FORM><SCRIPT>document.f.t.value = a + a.charCodeAt(0)</SCRIPT>",
      files, { charset: charset("koi8-r") });
    while (page.loading) await files.come(page, files.asked.at(-1).address.replace(SITE, ""));
    assert.deepEqual(page.controls().map(c => c.text).sort(), ["in", "\u04301072"]);
    assert.deepEqual(page.messages, []);
  },

  async "forms and links keep the bytes of the page's character set"() {
    const page = await open("<FORM ACTION=go><INPUT NAME=q VALUE='\xc1'></FORM><A HREF='\xc1.html'>&#1072;</A>", undefined,
      { charset: charset("koi8-r") });
    assert.equal(field(page), "\u0430");
    page.type(0, "\u0431\u4e2d");
    page.submit(0);
    assert.equal(page.request().address, `${SITE}go?q=%C2%3F`);
    let at;
    for (let y = 0; y < 150 && !at; y += 5) if (page.move(12, y) !== null) at = y;
    page.press(12, at);
    page.release(12, at);
    assert.equal(page.request().address, `${SITE}%C1.html`);
  },

  async "META refresh"() {
    const page = await open("<META HTTP-EQUIV=Refresh CONTENT='0; URL=next.html'><P>Wait");
    page.timers();
    const { address, replaces } = page.request();
    assert.deepEqual([address, replaces], [`${SITE}next.html`, true]);
    const later = await open("<META HTTP-EQUIV=Refresh CONTENT='60;url=\"next.html\"'><P>Wait");
    assert.ok(later.timers() > 50000);
    assert.equal(later.request(), null);
  },

  "character sets"() {
    const of = (text, type) => { const { text: t, charset } = read(bytes(text), type); return [t, charset.name]; };
    assert.deepEqual(of("caf\xe9 \x93x\x94"), ["caf\u00e9 \u201cx\u201d", "windows-1252"]);
    assert.deepEqual(of("caf\xc3\xa9"), ["caf\u00e9", "windows-1252"]);
    assert.deepEqual(of("\xc1", "text/html; charset=KOI8-R"), ["\u0430", "koi8-r"]);
    assert.deepEqual(of('<META HTTP-EQUIV="Content-Type" CONTENT="text/html; charset=iso-8859-2">\xb1')[1], "iso-8859-2");
    assert.deepEqual(of('<META CONTENT="text/html; charset=x-sjis" HTTP-EQUIV=x>\x82\xa0')[0].at(-1), "\u3042");
    assert.deepEqual(of("\xe9", "text/html; charset=nonsense"), ["\u00e9", "windows-1252"]);
    assert.deepEqual(of("\xef\xbb\xbfx", "text/html; charset=koi8-r")[0], "x");
    assert.equal(charset("shift_jis").through("a\u3042\u00e9"), "a?\u00e9");
    assert.deepEqual([...charset("windows-1251").encode("\u0436\u00a0")], [0xe6, 0xa0]);
  },

  async "the loader asks the proxy, once for each file"() {
    const calls = proxy(({ headers }) => ({ body: headers["X-Address"], headers: { "X-Status": "200",
      "X-Type": "image/gif", "X-Address": headers["X-Address"] } }));
    const files = new Files("19980401"), request = { address: "http://a.test/x.gif?1#part", referer: "http://a.test/p#q" };
    assert.equal(files.ready(request), null);
    const [one, two] = await Promise.all([files.fetch(request), files.fetch({ address: "http://a.test/x.gif?1" })]);
    assert.equal(one, two);
    assert.equal(files.ready(request), one);
    assert.deepEqual([one.status, one.type, one.address], [200, "image/gif", "http://a.test/x.gif?1"]);
    assert.equal(calls.length, 1);
    assert.deepEqual(calls[0], { url: "/fetch", method: "POST", body: "", headers: { "X-Address": "http://a.test/x.gif?1",
      "X-Method": "GET", "X-Referer": "http://a.test/p", "X-As-Of": "19980401" } });
    files.forget();
    await files.fetch(request);
    assert.equal(calls.length, 2);
  },

  async "the loader never asks for more than four at a time"() {
    let open = 0, most = 0;
    proxy(async () => { most = Math.max(most, ++open); await sleep(5); open--; return { headers: { "X-Status": "200", "X-Address": "x" } }; });
    const files = new Files();
    await Promise.all(Array.from({ length: 15 }, (_, i) => files.fetch({ address: `http://a.test/${i}` })));
    assert.equal(most, 4);
  },

  async "the loader sends forms, files too"() {
    const calls = proxy(() => ({ headers: { "X-Status": "200", "X-Address": "http://a.test/" } })), files = new Files();
    await files.send({ address: "http://a.test/cgi", method: "POST", headers: "Content-type: application/x-www-form-urlencoded\r\nContent-length: 3\r\n", body: bytes("a=b") });
    assert.equal(calls[0].headers["X-Type"], "application/x-www-form-urlencoded");
    assert.deepEqual(calls[0].body, bytes("a=b"));
    await files.send({ address: "http://a.test/cgi", method: "POST", headers: "", body: bytes("Content-Type: multipart/form-data; boundary=x\r\nContent-Length: 9\r\n\r\n--x\0\xff--") });
    assert.equal(calls[1].headers["X-Type"], "multipart/form-data; boundary=x");
    assert.deepEqual(calls[1].body, bytes("--x\0\xff--"));
  },

  async "the loader's own server, and its troubles"() {
    const calls = proxy(({ url }) => url === "/fetch" ? { status: 502, body: "no server named that\n" }
      : { headers: { "Content-Type": "text/html" }, body: "sample" }), files = new Files();
    const sample = await files.send({ address: "http://localhost:8098/pages/a.html#x" });
    assert.deepEqual([sample.status, sample.type, calls[0].url], [200, "text/html", "http://localhost:8098/pages/a.html"]);
    assert.deepEqual([(await files.send({ address: "http://b.test/" })).problem], ["no server named that"]);
    for (const address of ["file:///etc/passwd", "gopher://a.test/", "nonsense"]) {
      const reply = await files.send({ address });
      assert.equal(reply.status, 0);
      assert.ok(reply.problem);
    }
    assert.equal(calls.length, 2);
    globalThis.fetch = async () => { throw new TypeError("failed"); };
    assert.match((await files.send({ address: "http://b.test/" })).problem, /Is it still running/);
  },

  async "on a web site, the loader has only the samples"() {
    const calls = proxy(() => ({ headers: { "Content-Type": "text/html" }, body: "sample" })), files = new Files();
    const { location } = globalThis;
    globalThis.location = new URL("https://someone.github.io/layout98/");
    try {
      assert.equal((await files.send({ address: `${globalThis.location}pages/a.html` })).status, 200);
      for (const reply of [await files.send({ address: "http://b.test/" }), files.fetchNow({ address: "http://b.test/a.js" })])
        assert.match(reply.problem, /cannot load files from the Web/);
      assert.equal(calls.length, 1);
    } finally {
      globalThis.location = location;
    }
  },

  async "Stop goes on without what has not come"() {
    const files = new Held({ "now.js": "1" });
    let stops = 0;
    files.stop = () => { stops++; };
    const page = await open(`<SCRIPT>function more() { document.images[0].src = "b.gif" }</SCRIPT>
<IMG SRC=a.gif WIDTH=9 HEIGHT=9><SCRIPT SRC=a.js></SCRIPT><IMG SRC=late.gif>
<SCRIPT>document.write('<SCRIPT SRC=later.js></' + 'SCRIPT><FORM><INPUT VALUE=on></FORM>')</SCRIPT>`, files);
    assert.equal(page.controls().length, 0);
    const before = files.asked.length;
    page.stop();
    assert.deepEqual([page.loading, stops, field(page)], [0, 1, "on"]);
    assert.deepEqual([files.asked.length, files.now, page.messages], [before, [], []]);
    page.stop();		// nothing left to stop
    assert.deepEqual([page.loading, stops], [0, 1]);
  },

  async "after Stop, scripts can load again"() {
    const files = new Held({});
    const page = await open(`<BODY onLoad="document.images[0].src = 'c.gif'"><IMG SRC=a.gif WIDTH=9 HEIGHT=9>
<FORM><INPUT TYPE=button onClick="document.images[0].src = 'b.gif'"></FORM>`, files);
    page.stop();
    assert.deepEqual(files.asked.map(({ address }) => address), [`${SITE}a.gif`]);
    page.click(0);
    page.timers();
    assert.equal(files.asked.at(-1).address, `${SITE}b.gif`);
    assert.equal(page.loading, 1);
  },

  async "Stop leaves frames that have not come empty"() {
    const files = new Held({ "b.html": "<BODY><FORM><INPUT VALUE=b></FORM>" });
    const page = await open("<FRAMESET COLS='*,*'><FRAME SRC=a.html><FRAME SRC=b.html></FRAMESET>", files);
    await files.come(page, "b.html");
    page.stop();
    assert.deepEqual([page.loading, page.messages], [0, []]);
    assert.deepEqual(page.frames.map(frame => frame.controls().length), [0, 1]);
  },

  async "the loader drops what is on its way, and can fetch it later"() {
    const files = new Files(), signals = [];
    globalThis.fetch = (url, { signal }) => new Promise((done, fail) => {
      signals.push(signal);
      signal.addEventListener("abort", () => fail(signal.reason));
      if (signal.aborted) fail(signal.reason);
    });
    // One more than go at once.
    const waiting = [1, 2, 3, 4, 5].map(n => files.fetch({ address: `http://a.test/${n}`, kind: n === 1 ? "frame" : "image" }));
    await sleep(0);
    assert.equal(signals.length, 4);
    files.stop();
    const ends = await Promise.allSettled(waiting);
    assert.deepEqual(ends.map(({ status }) => status), Array(5).fill("rejected"));
    const calls = proxy(() => ({ headers: { "X-Status": "200", "X-Address": "http://a.test/2" }, body: "ok" }));
    assert.equal((await files.fetch({ address: "http://a.test/2", kind: "image" })).status, 200);
    assert.equal(calls.length, 1);
  },
};

// Stands for the browser's fetch and the server.  Returns the list of calls.
globalThis.location = new URL("http://localhost:8098/");
function proxy(answer) {
  const calls = [];
  globalThis.fetch = async (url, { method, headers, body }) => {
    const call = { url, method, headers, body };
    calls.push(call);
    const { status = 200, headers: back = {}, body: text = "" } = await answer(call);
    return new Response(text, { status, headers: back });
  };
  return calls;
}

for (const [name, test] of Object.entries(tests)) {
  said = [];
  try {
    await test();
    console.log(`ok ${name}`);
  } catch (error) {
    console.log(`FAIL ${name}: ${error.stack}`);
    process.exitCode = 1;
  }
}
