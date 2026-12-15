#!/usr/bin/env python3
"""meta.py: metamorphic check of the oracle TSVs. A mutant aN.c is its seed sN.c with some `x` replaced by `*&x`, so the program
the PARENT builds from the seed is the reference for what any compiler must build from the mutant. For each (mutant, mode) compare
the run-output signature of P1 and of the parent on the mutant with the parent's signature on the seed.
Usage: meta.py MUT.tsv SEED.tsv [list]   (prints a table; `list` prints every P1 mismatch)"""
import collections
import os
import sys


def load(path):
    rows = {}
    for n, line in enumerate(open(path)):
        if n == 0:
            continue
        f = line.rstrip('\n').split('\t')
        rows[(os.path.basename(f[0]), f[1])] = f
    return rows


mut = load(sys.argv[1])
seed = load(sys.argv[2])
tab = collections.Counter()
bad = []
for (name, mode), m in sorted(mut.items()):
    s = seed.get(('s' + name[1:], mode))
    if s is None:
        tab['no seed'] += 1
        continue
    ref_class, ref = s[2], s[3]
    p_class, p_sig, c_class, c_sig = m[2], m[3], m[4], m[5]
    if ref_class not in ('OK', 'WRONG'):
        tab['seed ' + ref_class] += 1
        continue
    pm = (p_class in ('OK', 'WRONG') and p_sig == ref)
    cm = (c_class in ('OK', 'WRONG') and c_sig == ref)
    tab['parent=%s p1=%s' % ('ref' if pm else 'DIFF(%s)' % p_class, 'ref' if cm else 'DIFF(%s)' % c_class)] += 1
    if not cm:
        bad.append((name, mode, ref_class, p_class, c_class, m[7][:70]))
for k, v in sorted(tab.items()):
    print('%6d  %s' % (v, k))
if len(sys.argv) > 3:
    for b in bad:
        print(*b)
else:
    print('P1 mismatches by file:', len({b[0] for b in bad}))
