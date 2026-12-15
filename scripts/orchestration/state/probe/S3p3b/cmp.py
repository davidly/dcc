#!/usr/bin/env python3
"""S3p3b scratch comparer: base compiler (no env) vs current compiler with extra env.

usage: cmp.py <base_wt> <cur_wt> <ENV=VAL[,ENV=VAL]|-> <modes: plain,g,gline,stk,nonarrow> <file>...
Compares .MAC bytes, stdout, stderr, rc. Prints DIFF lines and a summary.
"""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

BASE, CUR, ENVS, MODES = sys.argv[1:5]
FILES = [os.path.abspath(f) for f in sys.argv[5:]]
W = '/home/dave/dcc-plan/probe/S3p3b/w-run'
OPT = {'plain': [], 'g': ['-g'], 'gline': ['-gline'], 'stk': ['-fstack-check'], 'nonarrow': ['-fno-narrow']}
extra = {} if ENVS == '-' else dict(kv.split('=', 1) for kv in ENVS.split(','))


def run(wt, tag, path, mode, env):
    out = os.path.join(W, '%s.%s.%s.MAC' % (os.path.basename(path)[:-2], mode, tag))
    try:
        os.remove(out)
    except OSError:
        pass
    p = subprocess.run([wt + '/dcc'] + OPT[mode] + [path, '-o', out], cwd=wt, env=dict(os.environ, **env),
                       capture_output=True, text=True, errors='replace', timeout=900)
    mac = open(out, 'rb').read() if os.path.exists(out) else b''
    mac = mac.split(b'\n', 1)[1] if mac.startswith(b'; built with dcc') else mac
    if os.path.exists(out):
        os.remove(out)
    return mac, p.stdout, p.stderr, p.returncode


def one(job):
    path, mode = job
    a = run(BASE, 'b', path, mode, {})
    b = run(CUR, 'c', path, mode, extra)
    bad = [n for n, x, y in zip(('mac', 'out', 'err', 'rc'), a, b) if x != y]
    return path, mode, bad, a[3]


jobs = [(f, m) for f in FILES for m in MODES.split(',')]
n = d = 0
rcs = {}
with ThreadPoolExecutor(4) as ex:
    for path, mode, bad, rc in ex.map(one, jobs):
        n += 1
        rcs[rc] = rcs.get(rc, 0) + 1
        if bad:
            d += 1
            print('DIFF', os.path.basename(path), mode, ','.join(bad))
print('compared %d runs, %d differ, base rc histogram %s' % (n, d, rcs))
