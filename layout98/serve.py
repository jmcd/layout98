#!/usr/bin/env python3
# The contents of this file are subject to the Netscape Public License
# Version 1.0 (the "License"); you may not use this file except in
# compliance with the License. You may obtain a copy of the License at
# http://www.mozilla.org/NPL/
#
# Software distributed under the License is distributed on an "AS IS"
# basis, WITHOUT WARRANTY OF ANY KIND, either express or implied. See the
# License for the specific language governing rights and limitations
# under the License.
#
# The Original Code is Mozilla Communicator client code, released March
# 31, 1998.
#
# The Initial Developer of the Original Code is Netscape Communications
# Corporation. Portions created by Netscape are Copyright (C) 1998
# Netscape Communications Corporation. All Rights Reserved.
#
# Contributor(s): jmcd.

"""Serves the web page of layout98, and fetches pages from the Web for it.

usage: python3 serve.py [-p port] [folder]

A web page may not read other sites, so web/loader.js asks this server to, with

    POST /fetch
    X-Address: http://example.com/form     what to fetch
    X-Method: GET, or POST to send the body of this request, of type X-Type
    X-Referer: http://example.com/         optional
    X-As-Of: 19980401                      optional: as the Web Archive had it then

The answer is always application/octet-stream, so that a browser never shows or
runs it as a page of this server.  X-Status, X-Type and X-Address say what it was
and where it was found.  Without X-Status the answer is a message about why
nothing was fetched.

This must not become a way for other web sites to reach this computer or the
network it is on.  So:
- it listens on 127.0.0.1 only;
- it answers only when asked by the name localhost or 127.0.0.1, or a site whose
  name is made to lead here could read the answers (DNS rebinding);
- /fetch is only for its own pages, by the Origin and Sec-Fetch-Site headers;
- it looks a host up once, refuses it if any of its addresses is not public, and
  connects to the address it checked.  Each redirect goes through the same.
"""
import argparse
import http.client
import ipaddress
import re
import socket
import ssl
import sys
import threading
import time
import urllib.parse
import zlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

ARCHIVE = "web.archive.org"
AGENT = "Mozilla/4.0 (compatible; layout98)"
MAX_BODY = 16 << 20         # either way
MAX_REDIRECTS = 10
STEP_TIME, WHOLE_TIME = 15, 40      # seconds without a sign of life, and in all
# The archive shuts out whoever connects too often, so connections to it are used
# again, and after a refusal it is left alone for a while.
KEEP, REST = 4, 60


class Refused(Exception):
    """Why something was not fetched, for the person to read."""
    busy = False


BUSY = ("The Web Archive is turning this computer away for now, as it does after many "
        "requests in a short time. Try again in a few minutes.")


def is_public(text):
    """Whether an IP address, and any that is packed inside it, is on the open Internet."""
    try:
        ip = ipaddress.ip_address(text.partition("%")[0])
    except ValueError:
        return False
    if ip.version == 6:
        inside = [ip.ipv4_mapped, ip.sixtofour, *(ip.teredo or ())]
        if ip in ipaddress.ip_network("64:ff9b::/96"):
            inside.append(ipaddress.ip_address(int(ip) & 0xFFFFFFFF))
        if int(ip) >> 32 == 0:      # ::1.2.3.4, long out of use
            return False
        if not all(is_public(str(one)) for one in inside if one is not None):
            return False
        if ip.ipv4_mapped or ip in ipaddress.ip_network("64:ff9b::/96"):
            return True
    return ip.is_global and not ip.is_multicast


def split(address):
    """An address as (scheme, host, port, path with query), if it may be fetched."""
    address = address.partition("#")[0]
    if not re.fullmatch(r"[!-~]+", address):
        raise Refused(f"This is not a proper address: {address!r}")
    try:
        parts = urllib.parse.urlsplit(address)
        port = parts.port
    except ValueError:
        raise Refused(f"This is not a proper address: {address}") from None
    if parts.scheme not in ("http", "https"):
        raise Refused(f"Only http and https addresses can be loaded, not {address}")
    host = (parts.hostname or "").rstrip(".")
    if not host or not re.fullmatch(r"[a-z0-9._:-]+", host):
        raise Refused(f"There is no proper host name in {address}")
    port = port or (443 if parts.scheme == "https" else 80)
    if port not in (80, 443) and port < 1024:
        raise Refused(f"Port {port} is not for web pages: {address}")
    path = (parts.path or "/") + (f"?{parts.query}" if parts.query else "")
    return parts.scheme, host, port, path


class Fetcher:
    def __init__(self, look_up=socket.getaddrinfo, public=is_public):
        self.look_up = look_up      # the tests have others for these two
        self.public = public
        self.kept = []              # connections to the archive that are free
        self.lock = threading.Lock()
        self.rest_until = 0

    def connect(self, scheme, host, port, deadline):
        try:
            found = [(family, at) for family, _, _, _, at in
                     self.look_up(host, port, type=socket.SOCK_STREAM)]
        except (OSError, UnicodeError):
            found = []
        if not found:
            raise Refused(f"There is no server named {host}")
        if not all(self.public(at[0]) for _, at in found):
            raise Refused(f"{host} is on this computer or a private network, "
                          "which pages from the Web may not reach")
        problem = None
        for family, at in found:
            sock = socket.socket(family, socket.SOCK_STREAM)
            try:
                sock.settimeout(min(STEP_TIME, max(0.1, deadline - time.monotonic())))
                sock.connect(at)
                self.check_far(sock, host)
                if scheme == "https":
                    sock = ssl.create_default_context().wrap_socket(sock, server_hostname=host)
                return sock
            except OSError as error:
                sock.close()
                problem = error
            except Refused:
                sock.close()
                raise
        refused = Refused(f"{host} does not answer: {problem}")
        refused.busy = isinstance(problem, ConnectionRefusedError)
        raise refused

    def check_far(self, sock, host):
        """Computers can have public addresses at home, too: this one, and its neighbours."""
        here, there = (ipaddress.ip_address(name[0].partition("%")[0])
                       for name in (sock.getsockname(), sock.getpeername()))
        near = here == there or here.version == 6 and int(here) >> 64 == int(there) >> 64
        if near and self.public is is_public:
            raise Refused(f"{host} is on this computer or its network, "
                          "which pages from the Web may not reach")

    def once(self, address, method, body, headers, deadline):
        """One request and its answer, as (status, headers, body)."""
        scheme, host, port, path = split(address)
        again = host == ARCHIVE and scheme == "https"
        if again and time.monotonic() < self.rest_until:
            raise Refused(BUSY)
        usual = port == (443 if scheme == "https" else 80)
        name = f"[{host}]" if ":" in host else host
        with self.lock:
            connection = self.kept.pop() if again and self.kept else None
        old = connection is not None
        if not old:
            connection = http.client.HTTPConnection(host, port)
            try:
                connection.sock = self.connect(scheme, host, port, deadline)
            except Refused as error:
                if again and error.busy:
                    self.rest()
                    raise Refused(BUSY) from None
                raise
        keep = False
        try:
            connection.putrequest(method, path, skip_host=True, skip_accept_encoding=True)
            for key, value in {"Host": name if usual else f"{name}:{port}", "User-Agent": AGENT,
                               "Accept": "*/*", "Accept-Encoding": "gzip",
                               "Connection": "keep-alive" if again else "close",
                               **headers}.items():
                connection.putheader(key, value)
            if body is not None:
                connection.putheader("Content-Length", str(len(body)))
            connection.endheaders(body)
            reply = connection.getresponse()
            raw = bytearray()
            while piece := reply.read1(65536):
                raw += piece
                if len(raw) > MAX_BODY:
                    raise Refused(f"{address} is larger than {MAX_BODY >> 20} MB")
                if time.monotonic() > deadline:
                    raise Refused(f"{host} takes too long")
            if again and reply.status in (429, 503):
                self.rest(reply.headers.get("Retry-After", ""))
                raise Refused(BUSY)
            keep = again and reply.isclosed() and not reply.will_close
            return reply.status, reply.headers, unpack(bytes(raw), reply.headers, address)
        except ConnectionError if old else ():      # it had been closed meanwhile
            return self.once(address, method, body, headers, deadline)
        except (OSError, http.client.HTTPException, ValueError) as error:
            raise Refused(f"{host} did not give a proper answer: "
                          f"{error or type(error).__name__}") from None
        finally:
            with self.lock:
                if keep and len(self.kept) < KEEP:
                    self.kept.append(connection)
                else:
                    connection.close()

    def rest(self, seconds=""):
        seconds = min(int(seconds), 600) if re.fullmatch(r"\d{1,6}", seconds) else REST
        self.rest_until = time.monotonic() + seconds

    def fetch(self, address, method="GET", body=None, type=None, referer=None, as_of=None):
        """Follows redirects.  Returns (status, content type, final address, body)."""
        deadline = time.monotonic() + WHOLE_TIME
        for _ in range(MAX_REDIRECTS + 1):
            _, host, _, _ = split(address)
            old = as_of and host != ARCHIVE
            if old and method != "GET":
                raise Refused("The Web Archive keeps pages, not the programs that answered "
                              "forms, so this form cannot be sent to the past.")
            url = f"https://{ARCHIVE}/web/{as_of}id_/{address.partition('#')[0]}" if old else address
            headers = {}
            if referer and not old and re.fullmatch(r"https?://[!-~]+", referer):
                headers["Referer"] = referer.partition("#")[0]
            if body is not None:
                headers["Content-Type"] = type or "application/x-www-form-urlencoded"
            status, answer, content = self.once(url, method, body, headers, deadline)
            to = answer.get("Location")
            if old and status >= 400 and not answer.get("Memento-Datetime"):
                raise Refused(f"The Web Archive has no copy of {address}" if status == 404 else
                              f"The Web Archive could not show {address} (error {status})")
            if status not in (301, 302, 303, 307, 308) or not to:
                return status, answer.get("Content-Type", ""), address, content
            to = to.strip().encode("latin-1", "replace")
            to = urllib.parse.quote(to, safe="".join(map(chr, range(0x21, 0x7F))))
            if old:
                address, as_of = self.archived(address, as_of, to)
            else:
                address = urllib.parse.urljoin(address, to)
            if status in (301, 302, 303) and method != "GET":
                method, body = "GET", None
        raise Refused(f"{address} keeps sending the browser elsewhere")

    @staticmethod
    def archived(address, as_of, to):
        """Where a redirect by the Web Archive leads, and when: to the nearest copy
        it has, or to where the page itself once sent people."""
        found = re.fullmatch(rf"(?:https?://{re.escape(ARCHIVE)})?/web/(\d+)[a-z_]*/(.+)", to)
        if not found:
            return urllib.parse.urljoin(address, to), as_of
        there = found[2]
        if not re.match(r"https?://", there):
            there = "http://" + re.sub(r"^https?:/+", "", there)
        there = re.sub(r"^(http://[^/:]+):80(?=/|$)", r"\1", there)
        # It files example.com, www.example.com and www2.example.com as one.
        bare = [re.sub(r"^https?://(www\d*\.)?|/$", "", one).lower() for one in (address, there)]
        return address if bare[0] == bare[1] and found[1] != as_of else there, found[1]


def unpack(body, headers, address):
    how = headers.get("Content-Encoding", "").strip().lower()
    if how not in ("gzip", "x-gzip", "deflate") or not body:
        return body
    for bits in (47, -15):          # with a header, or, as some servers do it, without
        try:
            unzip = zlib.decompressobj(bits)
            plain = unzip.decompress(body, MAX_BODY + 1)
            if len(plain) > MAX_BODY:
                raise Refused(f"{address} is larger than {MAX_BODY >> 20} MB")
            return plain
        except zlib.error:
            continue
    return body                     # it only said so


class Handler(SimpleHTTPRequestHandler):
    fetcher = Fetcher()
    timeout = 60

    def allowed(self):
        """Whether whoever asks knows this server by its own name."""
        port = self.server.server_port
        hosts = [f"localhost:{port}", f"127.0.0.1:{port}"] + ["localhost", "127.0.0.1"] * (port == 80)
        if self.headers.get_all("Host", []) in [[host] for host in hosts]:
            return True
        self.answer(403, b"This server is only for this computer.\n")
        return False

    def do_GET(self):
        if self.allowed():
            super().do_GET()

    def do_HEAD(self):
        if self.allowed():
            super().do_HEAD()

    def do_POST(self):
        self.close_connection = True    # unless the whole body gets read
        if not self.allowed():
            return
        if self.path != "/fetch":
            return self.answer(404, b"There is nothing here.\n")
        site = self.headers.get("Sec-Fetch-Site", "same-origin")
        if self.headers.get("Origin") != f"http://{self.headers['Host']}" or site != "same-origin":
            return self.answer(403, b"Only this server's own page may ask.\n")
        length = self.headers.get("Content-Length", "")
        if not re.fullmatch(r"\d{1,9}", length) or int(length) > MAX_BODY:
            return self.answer(413, b"That is too much to send.\n")
        body = self.rfile.read(int(length))
        self.close_connection = False
        try:
            method = self.headers.get("X-Method", "GET")
            as_of = self.headers.get("X-As-Of")
            if method not in ("GET", "POST"):
                raise Refused(f"There is no method {method}")
            if as_of and not re.fullmatch(r"\d{4,14}", as_of):
                raise Refused(f"There is no date {as_of}")
            status, type, address, content = self.fetcher.fetch(
                self.headers.get("X-Address", ""), method, body if method == "POST" else None,
                self.headers.get("X-Type"), self.headers.get("X-Referer"), as_of)
        except Refused as error:
            return self.answer(502, f"{error}\n".encode())
        self.answer(200, content, {"X-Status": status, "X-Type": plain(type), "X-Address": address})

    def answer(self, status, body, headers={}):
        self.send_response(status)
        self.send_header("Content-Type", "application/octet-stream" if headers else "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Content-Disposition", "attachment")
        for key, value in headers.items():
            self.send_header(key, str(value))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store" if self.command == "POST" else "no-cache")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Cross-Origin-Resource-Policy", "same-origin")
        self.send_header("X-Frame-Options", "DENY")
        super().end_headers()

    def list_directory(self, path):
        self.send_error(404)

    def log_message(self, format, *args):
        pass


def plain(text):
    return re.sub(r"[^ -~]", "", text)


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, folder, port, fetcher=None):
        handler = type("Handler", (Handler,), {"fetcher": fetcher or Fetcher()})
        handler.protocol_version = "HTTP/1.1"
        super().__init__(("127.0.0.1", port),
                         lambda *args: handler(*args, directory=folder))

    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], OSError):     # someone who went away
            super().handle_error(request, client_address)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Serve layout98's page and fetch the Web for it.")
    parser.add_argument("-p", "--port", type=int, default=8098)
    parser.add_argument("folder", nargs="?", default="build/wasm/web")
    options = parser.parse_args()
    server = Server(options.folder, options.port)
    print(f"Open http://localhost:{server.server_port}/ (Ctrl-C stops)", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
