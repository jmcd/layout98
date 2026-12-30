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

// Gets files from the Web, through serve.py, and keeps them while the browser's
// tab is open: a page is opened anew after each resize and on the way back.
//
// A Files object is what engine.js takes files from.  A reply is
// { status, type, address, bytes, problem }: status 0 means that nothing came,
// and problem says why.
const ROOM = 64 << 20;		// bytes to keep
// A browser makes at most six connections to a server.  When a script cannot go
// on without a file, the page waits for it without taking in anything else (see
// fetchNow), and then there must be a connection free.
const AT_ONCE = 4;

const failure = (address, problem) => ({ status: 0, type: "", address, bytes: new Uint8Array(0), problem });
const bare = address => address.replace(/#.*/s, "");

// Whether this is a copy on a web site, such as GitHub Pages, where nothing can fetch
// from the Web: serve.py answers only to these names.
export const isHosted = () => !["localhost", "127.0.0.1"].includes(location.hostname);

let running = 0;
const queue = [];
async function inTurn(work) {
  if (running >= AT_ONCE) await new Promise(go => queue.push(go));
  else running++;
  try {
    return await work();
  } finally {
    if (queue.length) queue.shift()();
    else running--;
  }
}

export class Files {
  #kept = new Map();		// address -> { reply } or { coming }, the oldest first
  #size = 0;
  #stop = new AbortController();

  // asOf is a date, such as 19980401, to see the Web as the Web Archive had it
  // around then; "" is today.
  constructor(asOf = "") { this.asOf = asOf; }

  // A file that is here already, or null.
  ready({ address, kind }) { return kind === "frame" ? null : this.#kept.get(bare(address))?.reply ?? null; }

  // The same file asked for twice is fetched once, but a page for a frame anew.
  fetch(request) {
    const { signal } = this.#stop;
    if (request.kind === "frame") return inTurn(() => this.send(request, signal));
    const address = bare(request.address), kept = this.#kept.get(address);
    if (kept) return kept.coming ?? Promise.resolve(kept.reply);
    const coming = inTurn(() => this.ready(request) ?? this.send(request, signal)).then(reply => {
      // Unless fetchNow was faster, or it was dropped by a reload.
      if (this.#kept.get(address) === entry) this.keep(address, reply);
      return this.ready(request) ?? reply;
    }, error => {
      if (this.#kept.get(address) === entry) this.#kept.delete(address);
      throw error;
    });
    const entry = { coming };
    this.#kept.set(address, entry);
    return coming;
  }

  // Drop what is being fetched; whoever waits for it gets an error.
  stop() {
    this.#stop.abort();
    this.#stop = new AbortController();
  }

  // Without returning to the browser, so the tab stands still until it is here.
  fetchNow(request) {
    const here = this.ready(request);
    if (here) return here;
    const address = bare(request.address), [url, options, problem] = this.#ask(request);
    let reply;
    if (problem) reply = failure(address, problem);
    else try {
      const http = new XMLHttpRequest();
      http.open(options.method, url, false);
      http.overrideMimeType("text/plain; charset=x-user-defined");	// bytes, as U+F7xx
      for (const [name, value] of Object.entries(options.headers)) http.setRequestHeader(name, value);
      http.send(options.body);
      reply = this.#answer(address, url, http.status, name => http.getResponseHeader(name),
        Uint8Array.from(http.responseText, c => c.charCodeAt(0)));
    } catch (error) {
      reply = failure(address, String(error.message));
    }
    this.keep(address, reply);
    return reply;
  }

  // Fetches a page or a file whatever is here, and does not keep it.
  async send(request, signal) {
    const [url, options, problem] = this.#ask(request), address = bare(request.address);
    if (problem) return failure(address, problem);
    try {
      const reply = await fetch(url, { ...options, signal });
      return this.#answer(address, url, reply.status, name => reply.headers.get(name),
        new Uint8Array(await reply.arrayBuffer()));
    } catch (error) {
      if (signal?.aborted) throw error;
      return failure(address, `${address}\nThe server of this page, serve.py, does not answer. Is it still running?`);
    }
  }

  keep(address, reply) {
    address = bare(address);
    this.#size -= this.#kept.get(address)?.reply?.bytes.length ?? 0;
    this.#kept.delete(address);
    this.#kept.set(address, { reply });
    this.#size += reply.bytes.length;
    for (const [old, { reply: other }] of this.#kept) {
      if (this.#size <= ROOM) break;
      if (!other || old === address) continue;
      this.#kept.delete(old);
      this.#size -= other.bytes.length;
    }
  }

  // Fetch everything again from now on.
  forget() {
    this.#kept.clear();
    this.#size = 0;
  }

  // What to say to which server: [url, options for fetch, or a problem].
  #ask({ address, referer = "", method = "GET", headers = "", body = null }) {
    if (!URL.canParse(address)) return [null, null, `This is not a proper address: ${address}`];
    const { protocol, origin, href } = new URL(address);
    if (origin === location.origin) {		// a sample, from the server itself
      if (method === "GET") return [bare(href), { method, headers: {} }];
      return [null, null, `${address}\nThe sample pages have no programs to send forms to.`];
    }
    if (protocol !== "http:" && protocol !== "https:")
      return [null, null, `${address}\nOnly http: and https: addresses can be loaded.`];
    if (isHosted()) return [null, null, `${address}\nThis copy of layout98 cannot load files from the Web.`];
    let type = headers.match(/^content-type:\s*(.*?)\s*$/im)?.[1];
    if (method === "POST" && !type) {	// a form with files has its headers in the body
      const text = Array.from(body.subarray(0, 1024), c => String.fromCharCode(c)).join("");
      const end = text.indexOf("\r\n\r\n");
      type = text.slice(0, Math.max(0, end)).match(/^content-type:\s*(.*?)\s*$/im)?.[1];
      if (type) body = body.subarray(end + 4);
    }
    const ask = { "X-Address": bare(href), "X-Method": method };
    if (type) ask["X-Type"] = type;
    if (/^https?:/.test(referer) && !referer.startsWith(location.origin)) ask["X-Referer"] = bare(referer);
    if (this.asOf) ask["X-As-Of"] = this.asOf;
    return ["/fetch", { method: "POST", headers: ask, body: method === "POST" ? body : "" }];
  }

  #answer(address, url, status, header, bytes) {
    if (url !== "/fetch") return { status, type: header("Content-Type") ?? "", address, bytes };
    if (header("X-Status"))
      return { status: Number(header("X-Status")), type: header("X-Type") ?? "",
        address: header("X-Address"), bytes };
    if (status === 502) return failure(address, new TextDecoder().decode(bytes).trim());
    return failure(address, `${address}\nPages from the Web need the server that "make serve" starts.`);
  }
}
