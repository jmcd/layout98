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

"""usage: python3 tests/proxy.py
Tests serve.py with web servers of its own, on this computer.  To the proxy they
have other names, and it is told which local addresses to take for public ones."""
import gzip
import http.client
import os
import socket
import sys
import tempfile
import threading
import time
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import serve  # noqa: E402


class Site(BaseHTTPRequestHandler):
    """The rest of the Web."""
    protocol_version = "HTTP/1.1"
    seen = []           # (method, host, path, headers, body)
    connections = set()

    def do_GET(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.seen.append((self.command, self.headers["Host"], self.path, dict(self.headers), body))
        self.connections.add(self.client_address)
        host = self.headers["Host"].partition(":")[0]
        reply = PAGES.get(host + self.path)
        if not reply:
            return self.answer(404, b"<H1>Not here</H1>", {"Content-Type": "text/html"})
        self.answer(*reply)

    do_POST = do_GET

    def answer(self, status, body, headers):
        self.send_response(status)
        for key, value in headers.items():
            self.send_header(key, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


HTML = {"Content-Type": "text/html"}
PAGES = {
    "site.test/": (200, b"<TITLE>Home</TITLE>", HTML),
    "site.test/koi": (200, b"\xc1", {"Content-Type": "text/html; charset=koi8-r"}),
    "site.test/zipped": (200, gzip.compress(b"plain" * 9), {**HTML, "Content-Encoding": "gzip"}),
    "site.test/bomb": (200, gzip.compress(bytes(serve.MAX_BODY + 1)), {"Content-Encoding": "gzip"}),
    "site.test/moved": (302, b"", {"Location": "/there?a=1#part"}),
    "site.test/there?a=1": (200, b"there", HTML),
    "site.test/loop": (302, b"", {"Location": "/loop"}),
    "site.test/inside": (302, b"", {"Location": "http://inside.test/secret"}),
    "site.test/number": (302, b"", {"Location": "http://127.0.0.1:9999/"}),
    "site.test/file": (302, b"", {"Location": "file:///etc/passwd"}),
    "site.test/form": (200, b"thanks", HTML),
    "site.test/form-moved": (302, b"", {"Location": "/"}),
    "inside.test/secret": (200, b"secret", HTML),
}


def start(server):
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server.server_port


class Proxy(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.site = ThreadingHTTPServer(("127.0.0.1", 0), Site)
        cls.site.daemon_threads = True
        cls.site_port = start(cls.site)
        cls.folder = tempfile.TemporaryDirectory()
        with open(os.path.join(cls.folder.name, "index.html"), "w") as file:
            file.write("the page itself")
        # Every name leads to the site above; 127.0.0.1 is taken for public unless
        # it was asked for as inside.test or by number.
        def look_up(host, port, **options):
            cls.looked_up.append(host)
            if host == "nowhere.test":
                raise socket.gaierror
            at = {"inside.test": "127.0.0.2", "127.0.0.1": "127.0.0.2"}.get(host, "127.0.0.1")
            both = [at, "127.0.0.2"] if host == "half.test" else [at]
            return [(socket.AF_INET, socket.SOCK_STREAM, 6, "", (one, cls.site_port)) for one in both]
        cls.looked_up = []
        cls.fetcher = serve.Fetcher(look_up, lambda address: address == "127.0.0.1")
        cls.server = serve.Server(cls.folder.name, 0, cls.fetcher)
        cls.port = start(cls.server)

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.site.shutdown()
        cls.server.server_close()
        cls.site.server_close()
        cls.folder.cleanup()

    def setUp(self):
        Site.seen.clear()

    def ask(self, address="http://site.test/", method="POST", path="/fetch", body=b"", **headers):
        here = f"127.0.0.1:{self.port}"
        headers = {"Host": here, "Origin": f"http://{here}", "Sec-Fetch-Site": "same-origin",
                   "X-Address": address, **{k.replace("_", "-"): v for k, v in headers.items()}}
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=10)
        connection.request(method, path, body, {k: v for k, v in headers.items() if v is not None})
        reply = connection.getresponse()
        reply.body = reply.read()
        connection.close()
        return reply

    def refused(self, reply, words, status=502):
        self.assertEqual(reply.status, status, reply.body)
        self.assertIsNone(reply.getheader("X-Status"))
        self.assertIn(words, reply.body.decode())

    def test_a_page(self):
        reply = self.ask(X_Referer="http://site.test/before#part")
        self.assertEqual((reply.status, reply.getheader("X-Status")), (200, "200"))
        self.assertEqual(reply.body, b"<TITLE>Home</TITLE>")
        self.assertEqual(reply.getheader("X-Type"), "text/html")
        self.assertEqual(reply.getheader("X-Address"), "http://site.test/")
        sent = Site.seen[0][3]
        self.assertEqual(sent["Referer"], "http://site.test/before")
        self.assertNotIn("Origin", sent)
        self.assertNotIn("Cookie", sent)

    def test_the_browser_never_takes_the_answer_for_a_page(self):
        reply = self.ask()
        self.assertEqual(reply.getheader("Content-Type"), "application/octet-stream")
        self.assertEqual(reply.getheader("X-Content-Type-Options"), "nosniff")
        self.assertIsNone(reply.getheader("Access-Control-Allow-Origin"))

    def test_what_the_site_says(self):
        self.assertEqual(self.ask("http://site.test/koi").getheader("X-Type"), "text/html; charset=koi8-r")
        missing = self.ask("http://site.test/missing")
        self.assertEqual((missing.status, missing.getheader("X-Status")), (200, "404"))
        self.assertEqual(missing.body, b"<H1>Not here</H1>")

    def test_compressed(self):
        self.assertEqual(self.ask("http://site.test/zipped").body, b"plain" * 9)
        self.refused(self.ask("http://site.test/bomb"), "larger than")

    def test_redirects(self):
        reply = self.ask("http://site.test/moved")
        self.assertEqual((reply.body, reply.getheader("X-Address")), (b"there", "http://site.test/there?a=1#part"))
        self.refused(self.ask("http://site.test/loop"), "keeps sending")
        self.assertEqual(len([one for one in Site.seen if one[2] == "/loop"]), serve.MAX_REDIRECTS + 1)

    def test_forms(self):
        form = {"X_Method": "POST", "X_Type": "text/x-form", "body": b"a=%E9&b=1"}
        self.assertEqual(self.ask("http://site.test/form", **form).body, b"thanks")
        method, _, _, headers, body = Site.seen[-1]
        self.assertEqual((method, headers["Content-Type"], body), ("POST", "text/x-form", b"a=%E9&b=1"))
        self.assertEqual(self.ask("http://site.test/form-moved", **form).body, b"<TITLE>Home</TITLE>")
        self.assertEqual([one[0] for one in Site.seen[-2:]], ["POST", "GET"])
        self.assertEqual(Site.seen[-1][4], b"")

    def test_only_its_own_page_may_ask(self):
        for headers in ({"Origin": "http://evil.test"}, {"Origin": None}, {"Origin": "null"},
                        {"Origin": f"http://localhost:{self.port}"},
                        {"Sec_Fetch_Site": "cross-site"}, {"Sec_Fetch_Site": "same-site"}):
            self.refused(self.ask(**{k.replace("_", "-"): v for k, v in headers.items()}), "own page", 403)
        for host in ("evil.test", f"evil.test:{self.port}", "127.0.0.1", f"127.0.0.1:{self.port}.evil.test"):
            for method, path in (("POST", "/fetch"), ("GET", "/"), ("HEAD", "/")):
                reply = self.ask(method=method, path=path, Host=host, Origin=f"http://{host}")
                self.assertEqual(reply.status, 403, (host, method))
        self.assertEqual(self.ask(method="OPTIONS").status, 501, "so no other site may send X- headers")
        self.assertEqual(self.ask(method="GET").status, 404)
        self.assertEqual(Site.seen, [])

    def test_nothing_private(self):
        for address in ("http://inside.test/secret", "http://127.0.0.1/", "http://half.test/",
                        "http://site.test/inside", "http://site.test/number"):
            self.refused(self.ask(address), "private network")
        self.assertNotIn("/secret", [one[2] for one in Site.seen])

    def test_a_name_is_looked_up_once(self):
        self.looked_up.clear()
        self.ask()
        self.assertEqual(self.looked_up, ["site.test"])

    def test_which_addresses_are_public(self):
        for address in ("8.8.8.8", "2607:f8b0:4004::1", "::ffff:8.8.8.8", "64:ff9b::808:808"):
            self.assertTrue(serve.is_public(address), address)
        for address in ("127.0.0.1", "10.1.2.3", "172.16.0.1", "192.168.1.1", "169.254.169.254",
                        "100.64.0.1", "0.0.0.0", "224.0.0.1", "255.255.255.255", "::1", "::", "fe80::1%eth0",
                        "fd00::1", "ff02::1", "::ffff:127.0.0.1", "::127.0.0.1", "64:ff9b::7f00:1",
                        "64:ff9b::a01:203", "2002:7f00:1::", "2002:c0a8:101::", "nonsense", ""):
            self.assertFalse(serve.is_public(address), address)

    def test_the_real_rules_refuse_this_computer(self):
        for address in (f"http://127.0.0.1:{self.site_port}/", f"http://localhost:{self.site_port}/",
                        f"http://2130706433:{self.site_port}/", f"http://[::1]:{self.site_port}/",
                        f"http://0.0.0.0:{self.site_port}/", f"http://[::ffff:127.0.0.1]:{self.site_port}/"):
            with self.assertRaises(serve.Refused, msg=address):
                serve.Fetcher().fetch(address)
        self.assertEqual(Site.seen, [])

    def test_a_public_address_can_be_this_computers_own(self):
        fetcher = serve.Fetcher(self.fetcher.look_up)
        with socket.create_connection(("127.0.0.1", self.site_port)) as sock:
            with self.assertRaises(serve.Refused):
                fetcher.check_far(sock, "site.test")

    def test_odd_addresses(self):
        for address in ("", "file:///etc/passwd", "ftp://site.test/", "http:///", "http://site.test:22/",
                        "http://site.test:99999/", "http://site.test/a b", "javascript:1", "//site.test/",
                        "http://si te.test/", "http://site.test:x/"):
            self.assertEqual(self.ask(address).status, 502, address)
        self.refused(self.ask("http://site.test/file"), "Only http")
        self.refused(self.ask("http://nowhere.test/"), "no server named")
        self.refused(self.ask(X_Method="DELETE"), "no method")
        self.assertEqual(self.ask("http://user:pass@site.test/").getheader("X-Status"), "200")
        self.assertEqual(Site.seen[-1][1], f"site.test")

    def test_too_much(self):
        for length in ("-1", "x", str(serve.MAX_BODY + 1)):
            self.refused(self.ask(body=None, Content_Length=length), "too much", 413)

    def test_the_folder(self):
        self.assertEqual(self.ask(method="GET", path="/", Origin=None, Sec_Fetch_Site="none").body,
                         b"the page itself")
        self.assertEqual(self.ask(method="GET", path="/../serve.py").status, 404)


class Archive(unittest.TestCase):
    """How it asks the Web Archive, without a network."""
    def setUp(self):
        self.asked, self.answers, self.unknown = [], {}, []
        self.fetcher = serve.Fetcher()
        self.fetcher.once = self.once

    def once(self, address, method, body, headers, deadline):
        self.asked.append(address)
        status, to = self.answers.get(address, (200, None))
        found = {} if address in self.unknown else {"Memento-Datetime": "then"}
        return status, {"Location": to, "Content-Type": "text/html", **found}, b"old"

    def fetch(self, address, **options):
        return self.fetcher.fetch(address, as_of="19980401", **options)[2]

    def test_an_old_page(self):
        self.assertEqual(self.fetch("http://a.test/x?y"), "http://a.test/x?y")
        self.assertEqual(self.asked, ["https://web.archive.org/web/19980401id_/http://a.test/x?y"])

    def test_the_nearest_copy(self):
        first = "https://web.archive.org/web/19980401id_/http://a.test/"
        self.answers[first] = 302, "https://web.archive.org/web/19980503112233id_/http://www2.a.test:80/"
        self.assertEqual(self.fetch("http://a.test/"), "http://a.test/")
        self.assertEqual(self.asked[1], "https://web.archive.org/web/19980503112233id_/http://a.test/")

    def test_a_redirect_of_the_time(self):
        first = "https://web.archive.org/web/19980401id_/http://a.test/d"
        for to in ("/web/19980401id_/http://b.test:80/d/", "http://b.test/d/"):
            self.answers[first] = 301, to
            self.assertEqual(self.fetch("http://a.test/d"), "http://b.test/d/")
        self.answers[first] = 301, "/e/"
        self.assertEqual(self.fetch("http://a.test/d"), "http://a.test/e/")

    def test_what_was_missing_then_and_what_is_missing_now(self):
        address = "https://web.archive.org/web/19980401id_/http://a.test/gone"
        self.answers[address] = 404, None
        self.assertEqual(self.fetch("http://a.test/gone"), "http://a.test/gone")
        self.unknown.append(address)
        with self.assertRaisesRegex(serve.Refused, "has no copy of http://a.test/gone"):
            self.fetch("http://a.test/gone")

    def test_forms_cannot_go_there(self):
        with self.assertRaisesRegex(serve.Refused, "cannot be sent to the past"):
            self.fetch("http://a.test/", method="POST", body=b"")


class Manners(unittest.TestCase):
    """The archive shuts out those who connect too often."""
    def setUp(self):
        self.site = ThreadingHTTPServer(("127.0.0.1", 0), Site)
        self.site.daemon_threads = True
        port = start(self.site)
        self.fetcher = serve.Fetcher()
        self.connected = 0

        def connect(*args):
            self.connected += 1
            return socket.create_connection(("127.0.0.1", port), 5)
        self.fetcher.connect = connect
        self.url = f"https://{serve.ARCHIVE}/web/x"

    def tearDown(self):
        for connection in self.fetcher.kept:
            connection.close()
        self.site.shutdown()
        self.site.server_close()

    def once(self):
        return self.fetcher.once(self.url, "GET", None, {}, time.monotonic() + 5)[0]

    def test_one_connection_for_many_files(self):
        self.assertEqual([self.once() for _ in range(5)], [404] * 5)
        self.assertEqual(self.connected, 1)
        self.fetcher.kept[0].sock.shutdown(socket.SHUT_RDWR)
        self.assertEqual(self.once(), 404)
        self.assertEqual(self.connected, 2)

    def test_it_leaves_an_archive_alone_that_says_so(self):
        PAGES[f"{serve.ARCHIVE}/web/x"] = 429, b"", {"Retry-After": "30"}
        self.addCleanup(PAGES.pop, f"{serve.ARCHIVE}/web/x")
        for _ in range(3):
            with self.assertRaisesRegex(serve.Refused, "few minutes"):
                self.once()
        self.assertEqual(self.connected, 1)


if __name__ == "__main__":
    unittest.main()
