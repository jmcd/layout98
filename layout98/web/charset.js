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

// Which character a byte stands for, on pages of a time when that depended.
//
// The engine takes one byte per character.  A page in a character set like that
// goes in as it is, together with a table of what the bytes mean, and its forms
// send back the same bytes.  Text in any other, such as UTF-8 or Shift_JIS, is
// converted to Windows-1252 first, and what that lacks becomes "?".
const SINGLE = /^(ibm866|iso-8859-|koi8-|macintosh$|windows-|x-mac-)/;

class Charset {
  #decoder;
  #bytes;

  constructor(name) {
    this.name = name;				// as TextDecoder says it
    this.#decoder = new TextDecoder(name, { ignoreBOM: true });
    const characters = Array.from({ length: 256 }, (_, i) =>
      this.#decoder.decode(Uint8Array.of(i)));
    this.table = Uint16Array.from(characters, c => c.charCodeAt(0));
    this.#bytes = new Map(characters.map((c, i) => [c, i]).reverse());	// the first of any two
    this.#bytes.delete("\ufffd");
  }

  decode(bytes) { return this.#decoder.decode(bytes); }
  encode(text) { return Uint8Array.from(text, c => this.#bytes.get(c) ?? 0x3f); }
  // What the engine makes of a text.
  through(text) { return this.decode(this.encode(text)); }
}

const known = new Map();
// The one to use inside the engine for text in the character set of this name.
export function charset(name) {
  if (!SINGLE.test(name)) name = "windows-1252";
  if (!known.has(name)) known.set(name, new Charset(name));
  return known.get(name);
}

// TextDecoder's name for a character set, or null if it knows none like that.
function proper(label) {
  try {
    return new TextDecoder(label).encoding;
  } catch {
    return null;
  }
}

// Reads text of a Content-Type, HTML or otherwise, that may say its own character
// set, and else is probably in the usual one.  Returns { text, from, charset }: from
// is the name of its character set, and charset the Charset to give it to the engine in.
export function read(bytes, type = "", usual = "windows-1252") {
  const start = charset("windows-1252").decode(bytes.subarray(0, 8192));
  const meta = start.match(/<meta\b[^>]*?\bcharset\s*=\s*["']?\s*([\w:.-]+)/i);
  const label = type.match(/;\s*charset\s*=\s*["']?\s*([\w:.-]+)/i);
  let name = start.startsWith("ï»¿") ? "utf-8" : start.startsWith("ÿþ") ? "utf-16le"
    : start.startsWith("þÿ") ? "utf-16be" : label && proper(label[1]);
  if (!name && meta) {
    name = proper(meta[1]);
    if (name?.startsWith("utf-16")) name = "utf-8";	// or it could not have been read
  }
  if (!name) name = isUtf8(bytes) ? "utf-8" : usual;
  return { text: new TextDecoder(name).decode(bytes), from: name, charset: charset(name) };
}

// Bytes that are not meant as UTF-8 rarely imitate it.
function isUtf8(bytes) {
  try {
    new TextDecoder("utf-8", { fatal: true }).decode(bytes);
    return true;
  } catch {
    return false;
  }
}
