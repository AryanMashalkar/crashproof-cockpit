#!/usr/bin/env python3
"""Usage: record.py [--url http://localhost:8000]   Standard library only.

With the live demo running, drives the full attack once and writes replay.js,
so the page can be shown to someone who has no QNX target."""
import json
import pathlib
import sys
import threading
import time
import urllib.request

# keep in step with SCRIPT in live.html (seconds after a 3 s calm start)
SCRIPT = [(3.0, "hog"), (3.1, "brake"), (13.0, "kill"), (17.0, "brake"), (21.0, "reset"),
          (26.0, "rogue"), (36.0, "reset")]  # the rogue app lives 8 s
LENGTH_S = 42


def main(url):
    events, start = [], None

    def send(at, cmd):
        time.sleep(at)
        events.append({"t": int((time.monotonic() - start) * 1000), "c": cmd})
        urllib.request.urlopen(urllib.request.Request(f"{url}/cmd/{cmd}", method="POST"))

    last = None
    with urllib.request.urlopen(f"{url}/events", timeout=15) as stream:
        for line in stream:
            if not line.startswith(b"data:"):
                continue
            data = json.loads(line[5:])
            if start is None and not ("off" in data and "on" in data):
                continue  # the target is still booting
            if start is None:
                start = time.monotonic()
                for at, cmd in SCRIPT:
                    threading.Thread(target=send, args=(at, cmd), daemon=True).start()
            t = time.monotonic() - start
            if data != last:
                events.append({"t": int(t * 1000), "d": data})
                last = data
            if t > LENGTH_S:
                break
    events.sort(key=lambda e: e["t"])
    out = pathlib.Path(__file__).with_name("replay.js")
    out.write_text("window.REPLAY=" + json.dumps(events, separators=(",", ":")) + ";\n", newline="\n")
    print(f"wrote {out.name}: {len(events)} events")


if __name__ == "__main__":
    main(sys.argv[2] if sys.argv[1:2] == ["--url"] else "http://localhost:8000")
