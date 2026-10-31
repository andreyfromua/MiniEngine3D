#!/usr/bin/env python3
"""Dev server for the WebGL2 demo that disables caching.

`python3 -m http.server` lets mobile browsers cache the .wasm/.js/.data package,
so a rebuilt demo keeps loading the stale binary (and stale shaders). This sends
no-store on every response and the correct WASM mime type, so a plain reload on
the phone always fetches the current build.

Run from the repository root (the served path is resolved relative to the CWD):

    python3 apps/platformer_playable_demo/serve_nocache.py [port]   # default 8080
"""
import sys
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

DIRECTORY = "build-web/apps/platformer_playable_demo"
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080


class NoCacheHandler(SimpleHTTPRequestHandler):
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm"}

    def end_headers(self):
        self.send_header("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0")
        self.send_header("Pragma", "no-cache")
        self.send_header("Expires", "0")
        super().end_headers()

    def log_message(self, fmt, *args):  # keep the /__err? crash echoes readable
        sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))


httpd = ThreadingHTTPServer(("", PORT), partial(NoCacheHandler, directory=DIRECTORY))
print(f"Serving {DIRECTORY} on :{PORT} (no-cache) — http://0.0.0.0:{PORT}/platformer_playable_demo.html")
httpd.serve_forever()
