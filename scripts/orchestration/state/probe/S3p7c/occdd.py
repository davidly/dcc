#!/usr/bin/env python3
"""occdd.py <in.c> <outdir> [--tree PATH] [--mode peep|nopeep] [--want-same-on PATH]
Delta-debug the SET of `*&x` wraps of a mutant: keep a minimal subset of wraps (all others reverted to the bare name) such that
chk.sh (clang oracle) says the program built by --tree (default P1) is WRONG, while (if given) the tree --want-same-on is NOT
wrong with exactly the same source. One predicate run = dccmake + ntvcm (~10 s). Writes outdir/min.c and prints the kept wraps
with line numbers. Single-file probes only (sequential)."""
import argparse
import os
import re
import subprocess
import sys

pat = re.compile(r'\(\*&(\w+)\)|\*&(\w+)')


def build(src, ms, keep):
    out, pos = [], 0
    for k, m in enumerate(ms):
        name = m.group(1) or m.group(2)
        out.append(src[pos:m.start()])
        out.append(m.group(0) if k in keep else name)
        pos = m.end()
    out.append(src[pos:])
    return ''.join(out)


def chk(tree, path, mode):
    env = dict(os.environ, REPO=tree)
    p = subprocess.run(['timeout', '-k', '10', '180', '/home/dave/dcc-plan/bin/chk.sh', path, mode], env=env,
                       capture_output=True, text=True)
    last = p.stdout.strip().splitlines()[-1:] or ['']
    return last[0] == 'SAME', p.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src')
    ap.add_argument('out')
    ap.add_argument('--tree', default='/home/dave/dcc-wt/s3p7c')
    ap.add_argument('--mode', default='peep')
    ap.add_argument('--want-same-on', default='/home/dave/dcc-wt/s3p7c-base')
    ap.add_argument('--differ', action='store_true', help='predicate: the two trees print different output (both may be wrong)')
    a = ap.parse_args()
    src = open(a.src).read()
    ms = list(pat.finditer(src))
    os.makedirs(a.out, exist_ok=True)
    cand = os.path.join(a.out, 'cand.c')
    cache = {}
    runs = [0]

    def test(keep):
        key = frozenset(keep)
        if key in cache:
            return cache[key]
        open(cand, 'w').write(build(src, ms, keep))
        runs[0] += 1
        same, out1 = chk(a.tree, os.path.abspath(cand), a.mode)
        if a.differ:
            _, out2 = chk(a.want_same_on, os.path.abspath(cand), a.mode)
            res = out1 != out2
        else:
            res = not same
            if res and a.want_same_on:
                same2, _ = chk(a.want_same_on, os.path.abspath(cand), a.mode)
                res = same2
        cache[key] = res
        print('run %d keep %d -> %s' % (runs[0], len(keep), 'FAILS' if res else 'ok'), flush=True)
        return res

    cur = list(range(len(ms)))
    if not test(cur):
        print('the full mutant does not fail as specified')
        return 2
    n = 2
    while len(cur) >= 2:
        chunk = max(1, len(cur) // n)
        subsets = [cur[i:i + chunk] for i in range(0, len(cur), chunk)]
        reduced = False
        for s in subsets:
            if test(s):
                cur, n, reduced = s, 2, True
                break
        if not reduced:
            for s in subsets:
                comp = [x for x in cur if x not in s]
                if comp and test(comp):
                    cur, n, reduced = comp, max(n - 1, 2), True
                    break
        if not reduced:
            if n >= len(cur):
                break
            n = min(len(cur), n * 2)
    open(os.path.join(a.out, 'min.c'), 'w').write(build(src, ms, cur))
    for k in cur:
        m = ms[k]
        print('KEEP', src.count('\n', 0, m.start()) + 1, m.group(0))
    print('predicate runs', runs[0])


sys.exit(main())
