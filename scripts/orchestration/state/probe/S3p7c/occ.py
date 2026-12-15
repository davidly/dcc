#!/usr/bin/env python3
"""occ.py <in.c> <outdir>: for every `*&name` occurrence write v-only-N.c (just that one kept) and v-drop-N.c (that one removed).
Prints the number of occurrences. The occurrence forms are `(*&name)` and bare `*&name`."""
import os
import re
import sys

src = open(sys.argv[1]).read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
pat = re.compile(r'\(\*&(\w+)\)|\*&(\w+)')
ms = list(pat.finditer(src))
for n, keep in enumerate(ms):
    only = src
    drop = src
    # rebuild strings: only = all others reverted, drop = this one reverted
    pieces_only, pieces_drop, pos = [], [], 0
    for k, m in enumerate(ms):
        name = m.group(1) or m.group(2)
        pieces_only.append(src[pos:m.start()])
        pieces_drop.append(src[pos:m.start()])
        pieces_only.append(m.group(0) if k == n else name)
        pieces_drop.append(name if k == n else m.group(0))
        pos = m.end()
    pieces_only.append(src[pos:])
    pieces_drop.append(src[pos:])
    open(os.path.join(out, 'v-only-%02d.c' % n), 'w').write(''.join(pieces_only))
    open(os.path.join(out, 'v-drop-%02d.c' % n), 'w').write(''.join(pieces_drop))
    line = src.count('\n', 0, keep.start()) + 1
    print(n, 'line', line, keep.group(0))
print(len(ms), 'occurrences')
