#!/usr/bin/env python3
"""q1cls.py <list-of-DIFF-files> : classify DCC_NOSCAN1 diffs vs the unmodified compiler."""
import os, re, subprocess, sys
W = '/home/dave/dcc-wt/s3p5'
B = '/home/dave/dcc-wt/s3p5-base'
OUT = '/home/dave/dcc-plan/probe/S3p5/o'
norm_re = re.compile(r'\(ix[-+]\d+\)|\bix[-+]\d+|ld hl,-\d+|ld hl,\d+')


def comp(exe, root, f, env, tag):
    out = os.path.join(OUT, tag + '.mac')
    e = dict(os.environ)
    e.update(env)
    r = subprocess.run(['timeout', '-k', '10', '60', exe, '-I' + root, f, '-o', out], env=e,
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, cwd=root)
    try:
        txt = [l for l in open(out).read().splitlines() if not l.startswith('; built with dcc')]
    except OSError:
        txt = []
    return r.returncode, txt, r.stderr.decode(errors='replace')


tally = {}
for f in sys.stdin.read().split():
    rc0, a, e0 = comp(B + '/dcc', B, f, {}, 'qa')
    rc1, b, e1 = comp(W + '/dcc', W, f, {'DCC_NOSCAN1': '1'}, 'qb')
    if rc0 != rc1 or e0 != e1:
        cls = 'rc/err'
    elif len(a) != len(b):
        cls = 'LINECOUNT'
    else:
        d = [(x, y) for x, y in zip(a, b) if x != y]
        nd = [(x, y) for x, y in d if norm_re.sub('N', x) != norm_re.sub('N', y)]
        cls = 'frame-offsets-only' if not nd else 'STRUCT'
        if nd:
            print('STRUCT', f, nd[0])
    tally.setdefault(cls, []).append(f)
for k, v in tally.items():
    print(k, len(v))
    for f in v[:100]:
        print('  ', f)
