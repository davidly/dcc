#!/usr/bin/env python3
"""S3p3b Phase 0 trace analyzer (scratch).

usage: trace.py <worktree> <outjson> <file.c>...   (files compiled with DCC_S3P3B=1, 4 workers)
Aggregates per file: function count, V-line divergences (scan 1 vs scan 2) and D2R words
(state left behind by scan 2 relative to the state scan 2 started from), by symbol.
"""
import bisect, collections, json, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

WT = sys.argv[1]
OUT = sys.argv[2]
FILES = sys.argv[3:]
WORK = '/home/dave/dcc-plan/probe/S3p3b/w-run'
FLAGS = os.environ.get('FLAGS', '').split()

syms = []
for ln in subprocess.run(['nm', '-n', '-S', WT + '/dcc'], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) == 4 and p[2] in 'bBdD':
        syms.append((int(p[0], 16), int(p[1], 16), p[3]))
syms.sort()
starts = [s[0] for s in syms]


def sym_of(addr):
    i = bisect.bisect_right(starts, addr) - 1
    if i >= 0 and addr < syms[i][0] + max(syms[i][1], 1):
        return syms[i][2], addr - syms[i][0]
    return '?', addr


DELTA = ['label_id', 'errors', 'diag_err', 'warnings', 'nstrings', 'nglobals', 'ntypedefs', 'ndefs',
         'nextrns', 'anon_ctr', 'nstructs', 'nfields', 'src_gen', 'nenum']
ABS = ['local_size', 'nlocals', 'param_off', 'nulabels', 'posi', 'tokpos', 'line', 'tokline', 'has_call',
       'has_vla', 'stack_chk', 'static_seq', 'for_seq', 'for_decl_seq', 'cl_seq', 'licm_seq', 'block_seq',
       'scope_depth', 'vla_fwd', 'ulabel_hash', 'locals_hash']
KV = re.compile(r'(\w+)=(-?\d+)')


def s32(x):
    x &= 0xFFFFFFFF
    return x - (1 << 32) if x & 0x80000000 else x


def one(path):
    name = os.path.basename(path)[:-2]
    out = os.path.join(WORK, name + '.s3.mac')
    env = dict(os.environ, DCC_S3P3B='1')
    p = subprocess.run([WT + '/dcc'] + FLAGS + [path, '-o', out], env=env, capture_output=True, text=True,
                       errors='replace', timeout=600)
    try:
        os.remove(out)
    except OSError:
        pass
    res = {'rc': p.returncode, 'fn': 0, 'div': [], 'delta1': collections.Counter(), 'delta2': collections.Counter(),
           'd2r': collections.defaultdict(lambda: [0, 0, set()]), 'c1r': set(), 'trans': collections.Counter()}
    vs = collections.defaultdict(dict)
    for ln in p.stderr.splitlines():
        if ln.startswith('S3V '):
            _, tag, fn, rest = ln.split(' ', 3)
            vs[fn[3:]][tag] = {k: int(v) for k, v in KV.findall(rest)}
        elif ln.startswith('S3W '):
            parts = ln.split()
            tag = parts[1]
            fn = parts[2][3:]
            kv = dict(x.split('=') for x in parts[3:])
            addr = int(kv['addr'], 16)
            a = int(kv['a'], 16)
            b = int(kv['b'], 16)
            d1 = int(kv['d1'])
            s, off = sym_of(addr)
            if s.startswith('s3_'):
                continue
            if tag == 'D2R':
                e = res['d2r'][(s, off)]
                e[0] += 1
                if s32(b - a) == d1:
                    e[1] += 1
                else:
                    e[2].add((fn, a, b, d1))
            elif tag == 'D2':
                res['trans'][s] += 1
            elif tag == 'C1R':
                res['c1r'].add(s)
    for fn, d in vs.items():
        if not all(k in d for k in ('s0', 's1', 's1r', 's2', 's2r')):
            continue
        res['fn'] += 1
        for k in DELTA:
            d1 = d['s1'][k] - d['s0'][k]
            d2 = d['s2'][k] - d['s1r'][k]
            if d1:
                res['delta1'][k] += 1
            if d2:
                res['delta2'][k] += 1
            if d1 != d2:
                res['div'].append((fn, k, d1, d2))
        for k in ABS:
            if d['s1'][k] != d['s2'][k]:
                res['div'].append((fn, k, d['s1'][k], d['s2'][k]))
    return name, res


def main():
    agg = {'files': 0, 'fn': 0, 'rc': collections.Counter(), 'div': [], 'delta1': collections.Counter(),
           'delta2': collections.Counter(), 'd2r': collections.defaultdict(lambda: [0, 0, 0, []]),
           'c1r': collections.Counter(), 'trans': collections.Counter()}
    with ThreadPoolExecutor(4) as ex:
        for name, r in ex.map(one, FILES):
            agg['files'] += 1
            agg['fn'] += r['fn']
            agg['rc'][r['rc']] += 1
            for d in r['div']:
                agg['div'].append((name,) + tuple(d))
            agg['delta1'].update(r['delta1'])
            agg['delta2'].update(r['delta2'])
            for k, (n, eq, bad) in r['d2r'].items():
                e = agg['d2r']['%s+%d' % k]
                e[0] += n
                e[1] += eq
                e[2] += len(bad)
                if bad and len(e[3]) < 3:
                    e[3].append((name, sorted(bad)[:2]))
            for s in r['c1r']:
                agg['c1r'][s] += 1
            agg['trans'].update(r['trans'])
    json.dump(agg, open(OUT, 'w'), indent=1, default=list)
    print('files=%d fn=%d rc=%s div=%d' % (agg['files'], agg['fn'], dict(agg['rc']), len(agg['div'])))
    print('delta1(fn count per counter):', dict(agg['delta1']))
    print('delta2(fn count per counter):', dict(agg['delta2']))
    print('d2r words by symbol: %d distinct' % len(agg['d2r']))


main()
