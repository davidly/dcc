#!/usr/bin/env python3
"""an-stat.py <mode> [minrel]: read the per-host RG logs (STAT <file> <mode> <parent_lines> <cur_lines> <parent_rc> <cur_rc>)
and print the size distribution of .mac line counts parent -> P1 for one mode, split by rc pair; lists the files that grew
(rc equal, both 0) sorted by delta."""
import glob
import sys

mode = sys.argv[1] if len(sys.argv) > 1 else 'plain'
prefix = sys.argv[3] if len(sys.argv) > 3 else 'S3p7c-rg'
rows = {}
for log in glob.glob('/home/dave/dcc-wt/s3p7c/build/rgsplit/%s-*.log' % prefix):
    for line in open(log, errors='replace'):
        if not line.startswith('STAT '):
            continue
        p = line.split()
        if len(p) == 7 and p[2].rstrip(':') == mode:
            rows[p[1]] = (int(p[3]), int(p[4]), p[5], p[6])
print('mode', mode, 'files', len(rows))
same = sum(1 for v in rows.values() if v[0] == v[1])
print('equal line count', same)
cls = {}
for f, (pl, cl, prc, crc) in rows.items():
    if pl == cl:
        continue
    key = ('rc %s->%s' % (prc, crc)) if prc != crc else ('rc %s both' % prc)
    d = cls.setdefault(key, [0, 0, 0, 0])
    if cl > pl:
        d[0] += 1
        d[2] += cl - pl
    else:
        d[1] += 1
        d[3] += pl - cl
for k, (g, s, gl, sl) in sorted(cls.items()):
    print('%-14s grew %4d (+%d lines)  shrank %4d (-%d lines)' % (k, g, gl, s, sl))
grew = sorted(((cl - pl, f, pl, cl) for f, (pl, cl, prc, crc) in rows.items() if cl > pl and prc == crc == '0'), reverse=True)
print('grew with rc 0/0:', len(grew))
for d, f, pl, cl in grew[:int(sys.argv[2]) if len(sys.argv) > 2 else 25]:
    print('  +%5d  %5d -> %5d  %s' % (d, pl, cl, f.replace('/home/dave/dcc-plan/probe/', '')))
rel = [(cl - pl) / pl for f, (pl, cl, prc, crc) in rows.items() if cl > pl and prc == crc == '0' and pl > 0]
if rel:
    rel.sort()
    print('grew rc0/0 relative growth: median %.2f%% p90 %.2f%% max %.2f%%' % (100 * rel[len(rel) // 2], 100 * rel[int(len(rel) * .9)], 100 * rel[-1]))
