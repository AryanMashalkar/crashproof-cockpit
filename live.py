#!/usr/bin/env python3
"""Usage: live.py [--port 8000] -- QEMU_COMMAND...   Standard library only.

Runs the target, serves live.html, streams the bridge's @@ lines to the browser
and sends the attack buttons back over the target's serial input."""
import json
import pathlib
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

COMMANDS = ("hog", "kill", "reset")
# The serial input belongs to the target's console shell, so the demo is started
# by typing into it; bridge then owns that input.
BOOTED, START = "Starting misc", b"sh /system/etc/cc_live.sh /system/bin\n"


def type_line(target, data):
    target.stdin.write(data)
    target.stdin.flush()


def parse(line):
    """'@@ off 61 78 0 2 1500 0' -> (side, dict), else None."""
    p = line.split()
    if len(p) != 8 or p[0] != "@@" or p[1] not in ("off", "on"):
        return None
    try:
        frame, speed, state, missed, worst, idle = map(int, p[2:])
    except ValueError:
        return None
    return p[1], {"frame": frame, "speed": speed, "state": state, "missed": missed, "worst_us": worst, "idle": idle}


def main(argv):
    port = 8000
    if argv[:1] == ["--port"]:
        port, argv = int(argv[1]), argv[2:]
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
            if self.path == "/":
                body = page.read_bytes()
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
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

        def do_POST(self):
            name = self.path.removeprefix("/cmd/")
            # another web page must not be able to drive the target
            origin = self.headers.get("Origin")
            if origin and origin.split("//")[-1] != self.headers.get("Host"):
                self.send_error(403)
            elif name not in COMMANDS or target.poll() is not None:
                self.send_error(404)
            else:
                type_line(target, f"{name}\n".encode())
                self.send_response(204)
                self.end_headers()

    print(f"open http://localhost:{port}", flush=True)
    try:
        ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        target.kill()


if __name__ == "__main__":
    main(sys.argv[1:])
