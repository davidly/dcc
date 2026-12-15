#!/usr/bin/env python3
"""D-r5: narrowing build multiplicity by pass; init builds by pass."""
import os, re, subprocess, collections, sys

WT = '/home/dave/dcc-wt/d-r5'
KV = re.compile(r'(\w+)=(\S*)')
allt = sorted(f[:-2] for f in os.listdir(WT + '/tests') if f.endswith('.c'))
step = max(1, len(allt) // 300)
names = allt[::step][:300]
bypass = collections.defaultdict(collections.Counter)
per_site = collections.Counter()
sites = set()
maxmult = 0
for t in names:
    env = dict(os.environ, DCC_D5='1')
    p = subprocess.run([WT + '/dcc', 'tests/%s.c' % t, '-o',
                        '/home/dave/dcc-plan/probe/D-r5/o/y.mac'],
                       cwd=WT, env=env, capture_output=True, text=True)
    cnt = collections.Counter()
    for ln in p.stderr.splitlines():
        if ln.startswith('D5B'):
            d = dict(KV.findall(ln))
            bypass[d['tag']][d['pass']] += 1
            cnt[(d['fn'], d['tag'], d['pos'])] += 1
    for k, v in cnt.items():
        if k[1].startswith('narr_') and k[1] != 'narr_ret':
            per_site[v] += 1
for tag, c in sorted(bypass.items()):
    print(tag, dict(c))
print('narrowing builds per distinct (fn,tag,pos) site histogram', dict(sorted(per_site.items())))
