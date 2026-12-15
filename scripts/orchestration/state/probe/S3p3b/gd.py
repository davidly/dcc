#!/usr/bin/env python3
"""classify -g/-gline MAC diffs from rg-skip.txt: show differing lines kinds + whether any anon-struct hint"""
import re, subprocess, sys, os, collections
B, C = sys.argv[1:3]
files = sorted({(l.split()[1], l.split()[2]) for l in open('/home/dave/dcc-plan/probe/S3p3b/rg-skip.txt') if l.startswith('DIFF') and l.split()[3] == 'mac'})
W = '/home/dave/dcc-plan/probe/S3p3b/w-run/'
kinds = collections.Counter()
for f, m in files:
    opt = {'g': '-g', 'gline': '-gline'}[m]
    subprocess.run([B + '/dcc', opt, f, '-o', W + 'b.MAC'], cwd=C, capture_output=True)
    subprocess.run([C + '/dcc', opt, f, '-o', W + 'c.MAC'], cwd=C, capture_output=True, env=dict(os.environ, DCC_S3P3B_SKIP='1'))
    a = open(W + 'b.MAC', errors='replace').read().split('\n')[1:]
    b = open(W + 'c.MAC', errors='replace').read().split('\n')[1:]
    d = [(x, y) for x, y in zip(a, b) if x != y]
    src = open(os.path.join(C, f), errors='replace').read()
    anon = bool(re.search(r'\b(struct|union)\s*\{', src))
    shape = len(a) == len(b)
    sample = d[0] if d else None
    print(f, m, 'lines', len(a), len(b), 'ndiff', len(d), 'anon_src', anon, '|', (sample[0][:70], sample[1][:70]) if sample else '')
    kinds[(anon, shape)] += 1
print(kinds)
