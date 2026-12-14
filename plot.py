#!/usr/bin/env python3
"""Usage: plot.py off.csv on.csv [out.svg]. Standard library only."""
import csv
import sys

W, H, PAD, CAP_US, PERIOD_US = 1200, 220, 50, 50000, 16667


def panel(rows, title, top):
    n = len(rows)
    x = lambda i: PAD + i * (W - 2 * PAD) / max(n - 1, 1)
    y = lambda us: top + H - min(max(us, 0), CAP_US) * H / CAP_US
    out = [f'<text x="{PAD}" y="{top - 8}">{title}: {sum(r["missed"] == "1" for r in rows)} missed of {n} frames, '
           f'{sum(r["speed"] == "-1" for r in rows)} without signal</text>']
    for i, r in enumerate(rows):
        if r["speed"] == "-1":
            out.append(f'<rect x="{x(i):.1f}" y="{top}" width="1" height="{H}" fill="#bbb"/>')
        if r["missed"] == "1":
            out.append(f'<rect x="{x(i):.1f}" y="{top + H}" width="1" height="8" fill="#c00"/>')
    points = " ".join(f'{x(i):.1f},{y(int(r["lateness_us"])):.1f}' for i, r in enumerate(rows))
    out.append(f'<polyline points="{points}" fill="none" stroke="#06c"/>')
    out.append(f'<line x1="{PAD}" x2="{W - PAD}" y1="{y(PERIOD_US)}" y2="{y(PERIOD_US)}" stroke="#c00" stroke-dasharray="4"/>')
    out.append(f'<rect x="{PAD}" y="{top}" width="{W - 2 * PAD}" height="{H}" fill="none" stroke="#000"/>')
    return out


def main(off, on, dest="lateness.svg"):
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{2 * H + 140}" font-family="sans-serif">',
           '<rect width="100%" height="100%" fill="#fff"/>']
    for path, title, top in ((off, "Protection OFF", 40), (on, "Protection ON", H + 90)):
        with open(path, newline="") as f:
            rows = list(csv.DictReader(f))
        if not rows:
            sys.exit(f"{path}: no frames")
        svg += panel(rows, title, top)
    svg.append(f'<text x="{PAD}" y="{2 * H + 125}">Blue: frame lateness, clipped at {CAP_US // 1000} ms. '
               'Red dashes: 16.7 ms deadline. Red ticks: missed. Grey: no signal.</text></svg>')
    with open(dest, "w") as f:
        f.write("\n".join(svg))
    print("wrote", dest)


if __name__ == "__main__":
    main(*sys.argv[1:4])
