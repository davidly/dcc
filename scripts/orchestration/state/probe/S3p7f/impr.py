#!/usr/bin/env python3
"""impr.py <checked.csv> <scratch.csv>: per app present in both, print cells that changed (peep/nopeep cycles, sizes)
and a summary: improved cells, worse cells (must be 0)."""
import csv
import sys

COLS = ["peep_cycles", "nopeep_cycles", "peep_size", "nopeep_size"]


def load(path):
    with open(path, newline="") as f:
        return {r["app"]: r for r in csv.DictReader(f)}


base, cur = load(sys.argv[1]), load(sys.argv[2])
better = worse = apps = 0
for app in sorted(cur):
    if app not in base:
        continue
    cells = []
    for c in COLS:
        a, b = int(base[app][c]), int(cur[app][c])
        if a != b:
            cells.append("%s %d -> %d (%+.2f%%)" % (c, a, b, 100.0 * (b - a) / a))
            better += b < a
            worse += b > a
    if cells:
        apps += 1
        print("%-10s %s" % (app, "; ".join(cells)))
print("SUMMARY apps-changed=%d cells-better=%d cells-worse=%d" % (apps, better, worse))
