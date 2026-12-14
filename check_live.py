#!/usr/bin/env python3
"""Usage: check_live.py [flood_trials]   Standard library only.

With the live demo running, drops obstacles and checks the decisions QNX makes,
then repeats drops under CPU flood and reports how long each side took."""
import json
import random
import statistics
import sys
import time
import urllib.request

URL = "http://localhost:8000"


def send(cmd):
    urllib.request.urlopen(urllib.request.Request(f"{URL}/cmd/{cmd}", method="POST"), timeout=10)


def snapshot():
    with urllib.request.urlopen(f"{URL}/events", timeout=15) as stream:
        for line in stream:
            if line.startswith(b"data:"):
                data = json.loads(line[5:])
                if "off" in data and "on" in data:
                    return data


def expected(lane, mask):
    free = [n for n in (lane - 1, lane + 1) if 0 <= n <= 2 and not mask >> n & 1]
    return free[0] if mask >> lane & 1 and free else lane


def drop(mask, wait=4):
    before = snapshot()
    send(f"obs{mask}")
    time.sleep(wait)
    return before, snapshot()


def main(trials):
    wrong = 0
    for mask in [1, 2, 4, 7, 3, 6, 5, 2, 2, 2, 1, 4, 3, 7, 6]:
        before, after = drop(mask)
        for side in ("off", "on"):
            b, a = before[side], after[side]
            ok = a["obs_id"] != b["obs_id"] and a["lane"] == expected(b["lane"], mask) and 0 <= a["obs_ms"] < 200
            wrong += not ok
            if not ok:
                print("FAIL", side, "mask", mask, "lane", b["lane"], "->", a["lane"], "ms", a["obs_ms"])
    print(f"calm: {30 - wrong} of 30 decisions correct and under 200 ms")

    delays = {"off": [], "on": []}
    for _ in range(trials):
        send("hog")
        into = random.uniform(0.5, 5.0)
        time.sleep(into)
        _, after = drop(random.randint(1, 7), 11 - into)
        for side, seen in delays.items():
            seen.append(after[side]["obs_ms"])
    for side, seen in delays.items():
        print(f"flood {side}: median {statistics.median(seen)} max {max(seen)} "
              f"over200 {sum(d > 200 or d < 0 for d in seen)} of {len(seen)}")

    send("rogue")
    time.sleep(4)
    seen = snapshot()
    print("rogue app: off shows", seen["off"]["speed"], "| on shows", seen["on"]["speed"])
    time.sleep(8)
    send("reset")
    time.sleep(4)

    send("kill")
    time.sleep(4)
    before, after = drop(2)
    print("killed: off decided", after["off"]["obs_id"] != before["off"]["obs_id"],
          "| on decided", after["on"]["obs_id"] != before["on"]["obs_id"])
    send("reset")
    time.sleep(4)
    print("after reset, off state", snapshot()["off"]["state"])


if __name__ == "__main__":
    main(int(sys.argv[1]) if sys.argv[1:] else 20)
