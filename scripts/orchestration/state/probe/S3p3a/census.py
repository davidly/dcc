#!/usr/bin/env python3
# S3p3a census: compile each file with DCC_S3A=1 (trace of anonymous struct/union definitions)
# and summarise per file/site.  usage: census.py WT [files...]   (default tests/*.c)
import os, re, subprocess, sys, collections, glob
from concurrent.futures import ThreadPoolExecutor

WT = sys.argv[1]
files = sys.argv[2:] or sorted(glob.glob(WT + '/tests/*.c'))
L = re.compile(r'^S3A fn=(\S*) ctx=(\S*)/(\S*) gen=(\d+) pos=(\d+) line=(\d+) act=(\w+) kw=(\w+) sid=(\d+) ctr=(\d+) nsd=(\d+) nfd=(\d+) depth=(-?\d+) bias=(-?\d+) spd=(-?\d+)')

def one(path):
    env = dict(os.environ); env['DCC_S3A'] = '1'
    os.makedirs(WT + '/w-p', exist_ok=True)
    out = WT + '/w-p/c_%d.mac' % (abs(hash(path)) % 1000003)
    try:
        p = subprocess.run(['timeout', '-k', '5', '60', WT + '/dcc', path, '-o', out], cwd=WT, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    except Exception as e:
        return path, None
    try: os.remove(out)
    except OSError: pass
    rows = [L.match(l).groups() for l in p.stderr.splitlines() if l.startswith('S3A ')]
    return path, rows

def main():
    tot = collections.Counter()
    sites_all = collections.Counter()
    gen_drift = []
    depth0 = []
    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '4'))) as ex:
        for path, rows in ex.map(one, files):
            if not rows:
                continue
            name = os.path.basename(path)
            sites = collections.defaultdict(list)
            for r in rows:
                fn, ctx, sub, gen, pos, line, act, kw, sid, ctr, nsd, nfd, depth, bias, spd = r
                sites[(fn, pos)].append((ctx, sub, int(gen), int(sid), int(depth), int(bias), kw, int(line)))
                tot['creations'] += 1
                tot['act:' + act] += 1
                tot['ctx:%s/%s' % (ctx, sub)] += 1
                if int(depth) == 0: depth0.append((name, fn, pos, ctx, sub))
            nsite = len(sites)
            tot['files'] += 1
            tot['sites'] += nsite
            for k, v in sites.items():
                gens = set(x[2] for x in v)
                if len(gens) > 1: gen_drift.append((name, k, sorted(gens), [x[0] + '/' + x[1] for x in v]))
                tot['union_sites' if v[0][6] == 'union' else 'struct_sites'] += 1
                sites_all[len(v)] += 1
            print('%-12s sites=%d creations=%d' % (name, nsite, len(rows)))
    print('TOTAL', dict(tot))
    print('creations-per-site histogram', dict(sorted(sites_all.items())))
    print('sites with >1 generation:', len(gen_drift))
    for g in gen_drift[:20]: print('  ', g)
    print('creations at tag depth 0:', len(depth0))
    for d in depth0[:20]: print('  ', d)

main()
