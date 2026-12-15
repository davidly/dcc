#!/usr/bin/env python3
"""an-lines.py <mutant-log-glob> [<seed-log-glob>] [mode]: for every mutant aN.c of probe/S3p7c/mut (manifest: mutant -> seed)
compare the .mac line count the PARENT and the current tree produce for the mutant with the line count of its un-mutated seed.
Input: the STAT lines (`STAT <file> <mode> <parent_lines> <cur_lines> <parent_rc> <cur_rc>`) of per-host rgsplit logs, e.g.
'/home/dave/dcc-wt/s3p7c/build/rgsplit/S3p7c-rg-*.log'. The seed line count is taken from the second glob (default: the first),
where parent == cur for a seed. Prints how many mutants compile to exactly the seed's size before and after the fold and the
distribution of the remaining deltas."""
import glob
import sys

MODES = ('plain', 'g', 'gline', 'stk', 'nonarrow', 'c')
mut_glob = sys.argv[1]
seed_glob = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] not in MODES else mut_glob
mode = sys.argv[-1] if sys.argv[-1] in MODES else 'plain'


def load(g):
    rows = {}
    for log in glob.glob(g):
        for line in open(log, errors='replace'):
            p = line.split()
            if len(p) == 7 and p[0] == 'STAT' and p[2].rstrip(':') == mode:
                rows[p[1]] = (int(p[3]), int(p[4]), p[5], p[6])
    return rows


mrows = load(mut_glob)
srows = mrows if seed_glob == mut_glob else load(seed_glob)
man = [l.rstrip('\n').split('\t') for l in open('/home/dave/dcc-plan/probe/S3p7c/mut/manifest.tsv')][1:]
tot = pb = pc = miss = 0
deltas_p, deltas_c = [], []
for name, seed, _, _ in man:
    m = mrows.get('/home/dave/dcc-plan/probe/S3p7c/mut/' + name)
    s = srows.get(seed)
    if s is None and seed.startswith('/home/dave/dcc-wt/s3p7c/'):
        s = srows.get(seed[len('/home/dave/dcc-wt/s3p7c/'):])
    if m is None or s is None or s[2] != '0' or s[3] != '0' or (m[2] != '0' and m[3] != '0'):
        miss += 1
        continue
    ref = s[1]
    tot += 1
    if m[2] == '0':
        pb += (m[0] == ref)
        deltas_p.append(m[0] - ref)
    else:
        deltas_p.append(None)
    if m[3] == '0':
        pc += (m[1] == ref)
        deltas_c.append(m[1] - ref)
    else:
        deltas_c.append(None)
print('mutants with a compilable seed and a compilable mutant (parent or current): %d (skipped %d)' % (tot, miss))
print('line count == seed: parent %d (%.1f%%)   current %d (%.1f%%)' % (pb, 100.0 * pb / tot, pc, 100.0 * pc / tot))


def dist(d, label):
    ok = [x for x in d if x is not None]
    bigger = sorted(x for x in ok if x > 0)
    smaller = sorted(-x for x in ok if x < 0)
    print('%s: no output %d | equal %d | bigger than seed %d (median +%s max +%s) | smaller %d (median -%s)' % (
        label, len(d) - len(ok), sum(1 for x in ok if x == 0), len(bigger),
        bigger[len(bigger) // 2] if bigger else 0, bigger[-1] if bigger else 0, len(smaller),
        smaller[len(smaller) // 2] if smaller else 0))


dist(deltas_p, 'parent ')
dist(deltas_c, 'current')
