#!/usr/bin/env python3
"""rowcmp.py <old_rows.txt> <new_rows.txt>: compare two perf regression row lists ("    - app (mode) a -> b unit").
Prints removed rows, NEW rows and residual rows with % change."""
import re
import sys

PAT = re.compile(r"-\s+(\S+) \((\w+)\) ([\d,]+) -> ([\d,]+) (\w+)")


def rows(path):
    out = {}
    for line in open(path):
        m = PAT.search(line)
        if m:
            app, mode, a, b, unit = m.groups()
            out[(app, mode, unit)] = (int(a.replace(",", "")), int(b.replace(",", "")))
    return out


old, new = rows(sys.argv[1]), rows(sys.argv[2])
removed = sorted(set(old) - set(new))
added = sorted(set(new) - set(old))
kept = sorted(set(old) & set(new))
print("old %d new %d removed %d NEW %d residual %d" % (len(old), len(new), len(removed), len(added), len(kept)))
for k in removed:
    print("REMOVED  %-10s %-7s %-6s %s -> %s" % (k + old[k]))
for k in added:
    a, b = new[k]
    print("NEW      %-10s %-7s %-6s %s -> %s (%+.2f%%)" % (k + (a, b, 100.0 * (b - a) / a)))
for k in kept:
    a, b = new[k]
    print("RESIDUAL %-10s %-7s %-6s %s -> %s (%+.2f%%, was %s)" % (k + (a, b, 100.0 * (b - a) / a, old[k][1])))
