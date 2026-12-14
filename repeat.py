#!/usr/bin/env python3
"""Usage: repeat.py [trials] [url]   Standard library only.

With the live demo running, presses the brake at a random moment inside a CPU
flood, many times, and writes every measured lamp delay to
results/brake-trials.csv. So the demo numbers are not one lucky run."""
import json
import pathlib
import random
import statistics
import sys
import time
import urllib.request

LIMIT_MS = 200  # later than this, the car on the simulated road hits the wall


def summary(delays):
    """delays in ms, -1 = the lamp never lit. Never counts as late."""
    lit = [d for d in delays if d >= 0]
    late = sum(d < 0 or d > LIMIT_MS for d in delays)
    spread = (min(lit), round(statistics.median(lit)), max(lit)) if lit else (None,) * 3
    return dict(zip(("min", "median", "max"), spread), never=len(delays) - len(lit), late=late)


assert summary([5, 7, -1, 400]) == {"min": 5, "median": 7, "max": 400, "never": 1, "late": 2}


def main(trials, url):
    def send(cmd):
        urllib.request.urlopen(urllib.request.Request(f"{url}/cmd/{cmd}", method="POST"), timeout=10)

    def snapshot():
        with urllib.request.urlopen(f"{url}/events", timeout=15) as stream:
            for line in stream:
                if line.startswith(b"data:"):
                    data = json.loads(line[5:])
                    if "off" in data and "on" in data:
                        return data

    if snapshot()["off"]["state"] == 2:
        send("reset")
        time.sleep(5)
    out = pathlib.Path(__file__).with_name("results") / "brake-trials.csv"
    out.write_text("trial,seconds_into_flood,off_brake_ms,on_brake_ms\n", newline="\n")
    rows = []
    for n in range(1, trials + 1):
        into = random.uniform(0.5, 5.0)  # the flood lasts 8 s, the lamp 2.5 s
        send("hog")
        time.sleep(into)
        send("brake")
        time.sleep(11 - into)  # flood over and the serial link caught up
        data = snapshot()
        rows.append((n, round(into, 2), data["off"]["brake_ms"], data["on"]["brake_ms"]))
        print(*rows[-1], flush=True)
        with out.open("a", newline="\n") as f:  # a crash at trial 900 keeps 899
            f.write(",".join(map(str, rows[-1])) + "\n")

    print("off", summary([row[2] for row in rows]))
    print("on", summary([row[3] for row in rows]))


if __name__ == "__main__":
    main(int(sys.argv[1]) if sys.argv[1:] else 50, sys.argv[2] if sys.argv[2:] else "http://localhost:8000")
