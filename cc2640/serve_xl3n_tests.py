"""Serve only generated phone-test files for local download; no upload API."""

from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit


ROOT = Path(__file__).resolve().parent / "target-firmware" / "phone-tests"
ALLOWED = {"/", "/index.html", "/xl3n-test.xml", "/xl3n-red.xml",
           "/xl3n-test.png", "/xl3n-red.png", "/manifest.json"}


class DownloadHandler(SimpleHTTPRequestHandler):
    def do_GET(self):
        if urlsplit(self.path).path not in ALLOWED:
            self.send_error(404)
            return
        super().do_GET()

    def do_HEAD(self):
        if urlsplit(self.path).path not in ALLOWED:
            self.send_error(404)
            return
        super().do_HEAD()

    def end_headers(self):
        if urlsplit(self.path).path.endswith(".xml"):
            name = Path(urlsplit(self.path).path).name
            self.send_header("Content-Disposition", f'attachment; filename="{name}"')
        self.send_header("Cache-Control", "no-store")
        super().end_headers()


if __name__ == "__main__":
    with ThreadingHTTPServer(("0.0.0.0", 8765), partial(DownloadHandler, directory=str(ROOT))) as server:
        server.serve_forever()
