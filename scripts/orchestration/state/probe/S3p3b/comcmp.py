#!/usr/bin/env python3
"""COM comparison parent vs new: python3 comcmp.py PARENT_WT NEW_WT peep|nopeep file.c...
Builds each file with ./dccmake in both worktrees (same options as chk.sh) and compares T.COM bytes."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

PW, NW, MODE = sys.argv[1:4]
FILES = [os.path.abspath(f) for f in sys.argv[4:]]
W = '/home/dave/dcc-plan/probe/S3p3b/w-com-%s' % MODE


def build(wt, tag, f):
    d = os.path.join(W, os.path.basename(f)[:-2] + '.' + tag)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    p = subprocess.run(['./dccmake', 'dcc-input=' + f, 'dcc-output=T', 'dcc-build-dir=' + d, 'dcc-peep=' + ('true' if MODE == 'peep' else 'false'),
                        'dcc-stack-check=false', 'dcc-stack-bytes=4096', 'dcc-floatio=true', 'dcc-flongio=true'], cwd=wt,
                       capture_output=True, timeout=600)
    com = os.path.join(d, 'T.COM')
    data = open(com, 'rb').read() if os.path.exists(com) else None
    shutil.rmtree(d, ignore_errors=True)
    return p.returncode, data


def one(f):
    a, b = build(PW, 'p', f), build(NW, 'n', f)
    return f, a[0], b[0], a[1] == b[1], a[1] is not None


os.makedirs(W, exist_ok=True)
bad = 0
n = 0
with ThreadPoolExecutor(4) as ex:
    for f, ra, rb, same, have in ex.map(one, FILES):
        n += 1
        if not same or not have or ra != rb:
            bad += 1
            print('DIFF', os.path.basename(f), ra, rb, same, have)
print('compared %d files mode=%s, %d problem(s)' % (n, MODE, bad))
shutil.rmtree(W, ignore_errors=True)
sys.exit(1 if bad else 0)
