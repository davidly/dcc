#!/usr/bin/env python3
"""rowdiff.py <runall.log A> <runall.log B>: compare the `PERFORMANCE ... Regressions` lists of two runall logs.
Prints rows/apps in each, the apps only in A, only in B, and for common apps the rows that differ in size/count."""
import re
import sys


def rows(path):
    out = []
    on = False
    for line in open(path, errors='replace'):
        if 'Regressions:' in line:
            on = True
            continue
        m = re.match(r'\s+- (\S+) \((\w+)\) (.*)', line)
        if on and m:
            out.append((m.group(1), m.group(2), m.group(3).strip()))
        elif on and line.strip() and not line.startswith(' '):
            break
    return out


a, b = rows(sys.argv[1]), rows(sys.argv[2])
aa, bb = {r[0] for r in a}, {r[0] for r in b}
print('A: %d rows, %d apps   B: %d rows, %d apps' % (len(a), len(aa), len(b), len(bb)))
print('apps only in A (fixed in B): %s' % ' '.join(sorted(aa - bb)))
print('apps only in B (new in B): %s' % ' '.join(sorted(bb - aa)))
sa, sb = set(a), set(b)
print('rows identical in both: %d; rows only in A: %d; only in B: %d' % (len(sa & sb), len(sa - sb), len(sb - sa)))
for r in sorted(sa - sb)[:60]:
    if r[0] in bb:
        print('  A-only row of common app:', *r)
for r in sorted(sb - sa)[:60]:
    print('  B-only row:', *r)
