#!/usr/bin/env python3
"""Aggregate DCC_S3P1 image-diff (W) lines by symbol.
usage: imgdiff.py <dcc binary> <log>...   prints per symbol: functions touched, words, sample a->b
"""
import bisect, collections, re, subprocess, sys

dcc = sys.argv[1]
syms = []
base = None
for ln in subprocess.run(['nm', '-n', '-S', dcc], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) == 3 and p[2] == '__data_start':
        base = int(p[0], 16)
    if len(p) == 4 and p[2] in 'bBdD':
        syms.append((int(p[0], 16), int(p[1], 16), p[3]))
syms.sort()
starts = [s[0] for s in syms]


def sym_of(addr):
    i = bisect.bisect_right(starts, addr) - 1
    if i >= 0 and addr < syms[i][0] + max(syms[i][1], 1):
        return syms[i][2], addr - syms[i][0]
    return '?', addr


agg = collections.defaultdict(lambda: [set(), 0, []])
nfun = 0
for path in sys.argv[2:]:
    for ln in open(path, errors='replace'):
        if ln.startswith('D fn='):
            nfun += 1
        m = re.match(r'W fn=(\S+) off=([0-9a-f]+) a=([0-9a-f]+) b=([0-9a-f]+)', ln)
        if not m:
            continue
        fn, off, a, b = m.group(1), int(m.group(2), 16), m.group(3), m.group(4)
        name, rel = sym_of(base + off)
        e = agg[name]
        e[0].add((path, fn))
        e[1] += 1
        if len(e[2]) < 3:
            e[2].append('+%d:%s->%s' % (rel, a, b))
print('functions probed:', nfun)
for name, (fns, words, samp) in sorted(agg.items(), key=lambda kv: -len(kv[1][0])):
    print('%-40s funcs=%-5d words=%-7d %s' % (name, len(fns), words, ' '.join(samp)))
