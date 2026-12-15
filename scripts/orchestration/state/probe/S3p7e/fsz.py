#!/usr/bin/env python3
"""fsz.py <a.mac> <b.mac>: per-function instruction-line counts of two .mac files; prints functions that differ."""
import re
import sys


def funcs(path):
    out, cur = {}, None
    for line in open(path, errors="replace"):
        if line.startswith(";@dcc.lto begin "):
            cur = line.split()[-1]
            out[cur] = [0, []]
        elif line.startswith("; static function ") and cur is not None:
            out[line.split()[-1]] = out.pop(cur)
            cur = line.split()[-1]
        elif cur is not None and line.startswith("\t"):
            out[cur][0] += 1
            out[cur][1].append(re.sub(r"L\d+", "L", line.strip()))
        if line.startswith(";@dcc.lto end"):
            cur = None
    return out


a, b = funcs(sys.argv[1]), funcs(sys.argv[2])
for name in a:
    if name in b and a[name][1] != b[name][1]:
        print("%-36s %5d -> %5d" % (name, a[name][0], b[name][0]))
