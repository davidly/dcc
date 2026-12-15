#!/usr/bin/env python3
"""cens.py <base-merged.txt> <flip-merged.txt>: compare CENSUS key totals/apps (top-level keys only by default)."""
import sys


def load(p):
    out = {}
    for line in open(p):
        f = line.split()
        if len(f) == 3 and f[1].isdigit():
            out[f[0]] = (int(f[1]), int(f[2]))
    return out


a, b = load(sys.argv[1]), load(sys.argv[2])
allk = sorted(set(a) | set(b))
for k in allk:
    if k.count(".") > 1 and "-a" not in sys.argv:
        continue
    ta, aa = a.get(k, (0, 0))
    tb, ab = b.get(k, (0, 0))
    pct = (100.0 * (tb - ta) / ta) if ta else 0.0
    print("%-36s %8d %5d -> %8d %5d  %+7.1f%%" % (k, ta, aa, tb, ab, pct))
