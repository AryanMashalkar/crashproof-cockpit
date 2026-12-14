#!/usr/bin/env python3
"""Usage: live.py [--port 8000] [--lan] -- QEMU_COMMAND...   Standard library only.

Runs the target, serves live.html, streams the bridge's @@ lines to the browser
and sends the attack buttons back over the target's serial input.

--lan also lets a phone on the same network open phone.html and press the
attack buttons. It needs the random key printed at start."""
import hmac
import json
import pathlib
import secrets
import socket
import subprocess
import sys
import threading
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

COMMANDS = ("hog", "kill", "brake", "reset", "rogue") + tuple(f"obs{m}" for m in range(1, 8))
FIELDS = ("frame", "speed", "state", "missed", "worst_us", "idle", "prio", "lamp", "brake_ms",
          "obs_id", "lane", "obs_ms")
# The serial input belongs to the target's console shell, so the demo is started
# by typing into it; bridge then owns that input.
BOOTED, START = "Starting misc", b"sh /system/etc/cc_live.sh /system/bin\n"


def allowed(client, path, key):
    """This computer may do anything. Another one needs the key, --lan only."""
    if client == "127.0.0.1":
        return True
    given = urllib.parse.parse_qs(urllib.parse.urlsplit(path).query).get("k", [""])[0]
    return key is not None and hmac.compare_digest(given.encode(), key.encode())


def lan_address():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(("10.255.255.255", 1))  # no packet is sent
        except OSError:
            return "THIS-COMPUTER-IP"
        return s.getsockname()[0]


def type_line(target, data):
    target.stdin.write(data)
    target.stdin.flush()


def parse(line):
    """'@@ off 61 78 0 2 1500 0 10 0 -1' -> (side, dict of FIELDS), else None."""
    p = line.split()
    if len(p) != 2 + len(FIELDS) or p[0] != "@@" or p[1] not in ("off", "on"):
        return None
    try:
        values = [int(v) for v in p[2:]]
    except ValueError:
        return None
    return p[1], dict(zip(FIELDS, values))


def main(argv):
    port = 8000
    if argv[:1] == ["--port"]:
        port, argv = int(argv[1]), argv[2:]
    key = None
    if argv[:1] == ["--lan"]:
        key, argv = secrets.token_urlsafe(8), argv[1:]
    cmd = argv[1:] if argv[:1] == ["--"] else argv
    if not cmd:
        sys.exit(__doc__)
    page = pathlib.Path(__file__).with_name("live.html")
    latest = {}
    target = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def reader():
        for raw in target.stdout:
            line = raw.decode(errors="replace").strip()
            got = parse(line)
            if got:
                latest[got[0]] = got[1]
            else:
                print(line, flush=True)
                if BOOTED in line:
                    threading.Timer(3, type_line, (target, START)).start()
        print("target exited", flush=True)

    threading.Thread(target=reader, daemon=True).start()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            path = self.path.split("?")[0]
            if not allowed(self.client_address[0], self.path, key):
                return self.send_error(403)
            if path == "/phone":
                return self.send_file(page.with_name("phone.html"), "text/html")
            replay = page.with_name("replay.js")
            if path in ("/", "/game.html") or (path == "/replay.js" and replay.is_file()):
                file = replay if path == "/replay.js" else page if path == "/" else page.with_name("game.html")
                self.send_file(file, "text/javascript" if file == replay else "text/html")
            elif self.path == "/events":
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.end_headers()
                try:
                    while target.poll() is None:
                        self.wfile.write(f"data: {json.dumps(latest)}\n\n".encode())
                        self.wfile.flush()
                        time.sleep(0.1)
                except OSError:
                    pass  # browser closed
            else:
                self.send_error(404)

        def send_file(self, file, kind):
            if not file.is_file():
                return self.send_error(404)
            body = file.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", f"{kind}; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_POST(self):
            name = urllib.parse.urlsplit(self.path).path.removeprefix("/cmd/")
            # another web page must not be able to drive the target
            origin = self.headers.get("Origin")
            if not allowed(self.client_address[0], self.path, key) or (
                    origin and origin.split("//")[-1] != self.headers.get("Host")):
                self.send_error(403)
            elif name not in COMMANDS or target.poll() is not None:
                self.send_error(404)
            else:
                type_line(target, f"{name}\n".encode())
                self.send_response(204)
                self.end_headers()

    print(f"open http://localhost:{port}", flush=True)
    if key:
        print(f"phone: http://{lan_address()}:{port}/phone?k={key}", flush=True)
    try:
        ThreadingHTTPServer(("0.0.0.0" if key else "127.0.0.1", port), Handler).serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        target.kill()


if __name__ == "__main__":
    main(sys.argv[1:])
