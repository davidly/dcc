#!/usr/bin/env python3
"""Compile each listed app with the scratch compiler with and without the M1 rewrite
suppressed (DCC_S2E2_SUP=m: object merges, f: field-name operands) and compare the .MAC.
usage: sup.py <list-file> <letter> [extra dcc flags]"""
import os, subprocess, sys, hashlib
from concurrent.futures import ThreadPoolExecutor

WT = '/home/dave/dcc-wt/s2e2-sup'
REPO = '/home/dave/dcc-wt/s2e2'
HERE = os.path.dirname(os.path.abspath(__file__))
SEEDS = os.path.join(HERE, 'seeds')
os.makedirs(SEEDS, exist_ok=True)


def source(suite, app):
    if suite == 'tests':
        return os.path.join(REPO, 'tests', app)
    path = os.path.join(SEEDS, app)
    if not os.path.exists(path):
        seed = app[4:-2]
        subprocess.run([sys.executable, os.path.join(REPO, 'scripts', 'clang-oracle-fuzz.py'),
                        '--generate', seed, path], cwd=REPO, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=True)
    return path


def compile_one(path, sup, flags, out):
    env = dict(os.environ)
    env['DCC_S2E2_SUP'] = sup
    r = subprocess.run([WT + '/dcc'] + flags + [path, '-o', out], env=env,
                       capture_output=True, text=True, cwd=WT)
    return r.returncode, r.stderr


def work(item):
    suite, app, kinds = item
    path = source(suite, app)
    base = os.path.join(HERE, 'sw', app)
    os.makedirs(os.path.dirname(base), exist_ok=True)
    rc0, e0 = compile_one(path, '', FLAGS, base + '.0.mac')
    rc1, e1 = compile_one(path, LETTER, FLAGS, base + '.1.mac')
    same = (rc0 == rc1 and open(base + '.0.mac').read() == open(base + '.1.mac').read()) if rc0 == 0 and rc1 == 0 else (rc0 == rc1)
    return suite, app, kinds, rc0, rc1, same


LETTER = sys.argv[2]
FLAGS = sys.argv[3:]
items = [l.split() for l in open(sys.argv[1]) if l.strip()]
with ThreadPoolExecutor(max_workers=4) as pool:
    results = list(pool.map(work, items))
same = [r for r in results if r[5]]
diff = [r for r in results if not r[5]]
print('neutral', len(same), 'different', len(diff))
for r in diff:
    print('DIFF', r[0], r[1], r[2], 'rc', r[3], r[4])
