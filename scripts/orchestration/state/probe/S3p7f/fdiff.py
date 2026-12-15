#!/usr/bin/env python3
"""fdiff.py <a.mac> <b.mac> <func> [context]: unified diff of one function's instruction lines (labels normalised)."""
import difflib
import re
import sys


def func(path, name):
    lines, cur = [], None
    for line in open(path, errors="replace"):
        if line.startswith(";@dcc.lto begin "):
            cur = line.split()[-1]
        elif line.startswith("; static function "):
            cur = line.split()[-1]
        elif line.startswith(";@dcc.lto end"):
            cur = None
        if cur in (name, "_" + name) and (line.startswith("\t") or re.match(r"^[A-Za-z_?@$][\w?@$]*:", line)):
            lines.append(re.sub(r"L\d+", "L", line.rstrip()))
    return lines


a = func(sys.argv[1], sys.argv[3])
b = func(sys.argv[2], sys.argv[3])
ctx = int(sys.argv[4]) if len(sys.argv) > 4 else 2
print("%s: %d -> %d" % (sys.argv[3], len(a), len(b)))
for line in difflib.unified_diff(a, b, "par", "flip", n=ctx, lineterm=""):
    print(line)
