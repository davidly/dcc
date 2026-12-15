#!/usr/bin/env python3
"""ASan/UBSan sweep: python3 asan.py DCC REPO flag file.c... ; reports any compile that prints a sanitizer error."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

DCC, REPO, FLAG = sys.argv[1:4]
FILES = sys.argv[4:]
W = '/home/dave/dcc-plan/probe/S3p3b/w-run'
env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0', UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')


def one(f):
    o = os.path.join(W, os.path.basename(f)[:-2] + '.san.mac')
    p = subprocess.run([DCC, '-I.'] + ([FLAG] if FLAG != '-' else []) + [f, '-o', o], cwd=REPO, env=env, capture_output=True,
                       text=True, errors='replace', timeout=1200)
    if os.path.exists(o):
        os.remove(o)
    bad = 'Sanitizer' in p.stderr or 'runtime error' in p.stderr or p.returncode < 0 or p.returncode == 134
    return f, bad, p.stderr[:600] if bad else ''


bad = 0
with ThreadPoolExecutor(4) as ex:
    for f, b, e in ex.map(one, FILES):
        if b:
            bad += 1
            print('SAN', f, e)
print('swept %d files flag=%s, %d sanitizer finding(s)' % (len(FILES), FLAG, bad))
sys.exit(1 if bad else 0)
