#!/usr/bin/env python3
"""update_test_server.py <file> <port> [releases.json]: answers the in-game updater's tests as GitHub's servers would
(tools/tests/update_test.sh): the file whole with its size, in chunks, through redirects (absolute and relative, to
another host as GitHub's release downloads do), a 404, endless redirects, a download cut short; and /releases, the
list of releases given."""
import http.server
import sys

DATA = open(sys.argv[1], "rb").read()
RELEASES = open(sys.argv[3], "rb").read() if len(sys.argv) > 3 else b"[]"


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def send(self, code, headers, body=b""):
        self.send_response(code)
        for k, v in headers:
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        p = self.path.split("?")[0]
        if p.endswith("/releases"):
            self.send(200, [("Content-Type", "application/json"), ("Content-Length", str(len(RELEASES)))], RELEASES)
        elif p == "/sized":
            self.send(200, [("Content-Length", str(len(DATA)))], DATA)
        elif p in ("/chunked", "/chunked-2"):
            self.send_response(200)
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            at, size = 0, 1
            while at < len(DATA):
                part = DATA[at:at + size]
                self.wfile.write(b"%x\r\n" % len(part) + part + b"\r\n")
                at += len(part)
                size = size * 3 + 7 if size < 70000 else 1000
            self.wfile.write(b"0\r\n\r\n")
        elif "/download/" in p:  # a release asset: GitHub redirects to its storage host
            self.send(302, [("Location", "https://release-assets.example.test/chunked-2"), ("Content-Length", "0")])
        elif p == "/redirect":
            self.send(302, [("Location", "https://objects.example.test/sized"), ("Content-Length", "0")])
        elif p == "/redirect-relative":
            self.send(301, [("Location", "/sized"), ("Content-Length", "0")])
        elif p == "/loop":
            self.send(302, [("Location", "/loop"), ("Content-Length", "0")])
        elif p == "/cut":
            self.send_response(200)
            self.send_header("Content-Length", str(len(DATA)))
            self.end_headers()
            self.wfile.write(DATA[: len(DATA) // 2])
        else:
            self.send(404, [("Content-Length", "9")], b"not found")
        self.close_connection = True


http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[2])), Handler).serve_forever()
