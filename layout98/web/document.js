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

// What to open for something that came from the Web: a document is { html, charset,
// address, files }, where charset is what to give the text to the engine in, and
// files is where its images and so on come from (see loader.js).
import { charset, read } from "./charset.js";

// For a reply that is a whole page: { address, status, type, bytes }.  Throws an
// Error if it cannot be shown.
export function makeDocument(reply, files) {
  const { address, status, bytes } = reply;
  const type = reply.type.replace(/;.*/s, "").trim().toLowerCase();
  if (!bytes.length)
    throw new Error(`${address}\nThe server sent nothing${status === 200 ? "" : `, but the error ${status}`}.`);
  if (/^image\/(gif|p?jpeg|jpg|(x-)?png|x-xbitmap|x-xbm)$/.test(type)) {
    files.keep?.(address, reply);
    return { address, files, charset: charset("windows-1252"),
      html: `<TITLE>${address.replace(/.*\//s, "").replace(/[<&]/g, "")}</TITLE><IMG SRC="${address.replaceAll('"', "%22")}">` };
  }
  const { text, charset: inside } = read(bytes, reply.type);
  const html = /^(text\/html|application\/xhtml\+xml)$/.test(type)
    || !type.startsWith("text/") && /^\s*<(!|html|head|title|body)/i.test(text.slice(0, 1000));
  if (!html && !/^text\/|^$|^application\/(x-)?javascript$/.test(type))
    throw new Error(`${address}\nThis is a file of type ${type}, which cannot be shown here.`);
  return { address, files, charset: inside, html: html ? text : `<PLAINTEXT>${text}` };
}

// A frame has to have some document, or its frameset would wait for it for ever.
export const emptyDocument = (address, files, inside = charset("windows-1252")) =>
  ({ address, files, charset: inside, html: "" });
export const lostDocument = (address, files) =>
  ({ ...emptyDocument(address, files), html: "<BODY>This page cannot be loaded.\n" });
