#!/usr/bin/env python3
# S3p3a Phase 0 probes: key stability/uniqueness and output identity.
# usage: probes.py [probe.c ...]   (default: every *.c in this directory except census.py inputs)
import os, re, subprocess, sys, glob, collections

HERE = os.path.dirname(os.path.abspath(__file__))
CUR = '/home/dave/dcc-wt/s3p3a/dcc'
BASE = '/home/dave/dcc-wt/s3p3a-base/dcc'
W = os.path.join(HERE, 'w-x')
L = re.compile(r'^S3A fn=(\S*) ctx=(\S*)/(\S*) gen=(\d+) pos=(\d+) line=(\d+) act=(\w+) kw=(\w+) sid=(\d+)')
MODES = [('plain', []), ('g', ['-g']), ('gline', ['-gline'])]

def run(exe, src, flags, env_extra, out):
    env = dict(os.environ); env.update(env_extra)
    p = subprocess.run(['timeout', '-k', '5', '60', exe] + flags + [src, '-o', out], cwd=HERE, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    mac = open(out, 'rb').read() if os.path.exists(out) else b''
    return p.returncode, mac, p.stdout, p.stderr

def trace(stderr):
    return [m.groups() for m in (L.match(l) for l in stderr.splitlines() if l.startswith('S3A ')) if m]

def main():
    os.makedirs(W, exist_ok=True)
    files = sys.argv[1:] or sorted(glob.glob(HERE + '/*.c'))
    for f in files:
        src = os.path.basename(f)
        row = [src]
        for mname, flags in MODES:
            o1 = W + '/b.mac'; o2 = W + '/c0.mac'; o3 = W + '/c1.mac'; o4 = W + '/c1a.mac'
            rb = run(BASE, src, flags, {}, o1)
            r0 = run(CUR, src, flags, {}, o2)
            r1 = run(CUR, src, flags, {'DCC_S3A_REUSE': '1', 'DCC_S3A': '1'}, o3)
            r1a = run(CUR, src, flags, {'DCC_S3A_REUSE': '1', 'DCC_BIND_AUDIT': '1'}, o4)
            rn = run(CUR, src, flags, {'DCC_S3A': '1'}, W + '/n.mac')
            strip = lambda m: re.sub(rb'^; built with dcc.*$', b'', m, flags=re.M)
            neutral = (rb[0], strip(rb[1]), rb[2]) == (r0[0], strip(r0[1]), r0[2])
            same = (rb[0], strip(rb[1]), rb[2]) == (r1[0], strip(r1[1]), r1[2]) and \
                   (rb[0], strip(rb[1])) == (r1a[0], strip(r1a[1]))
            if mname == 'plain':
                tn, tr = trace(rn[3]), trace(r1[3])
                sites_n = collections.defaultdict(list)
                for t in tn: sites_n[(t[0], t[4])].append(t[1] + '/' + t[2])
                sites_r = collections.defaultdict(list)
                for t in tr: sites_r[(t[0], t[4])].append((t[1] + '/' + t[2], t[6], t[8], t[3]))
                nsites = len(sites_r)
                loc = {k: v for k, v in sites_r.items() if v[0][0] != 'top/'}
                new_per_site = [sum(1 for x in v if x[1] == 'new') for v in loc.values()]
                sids = [v[0][2] for v in loc.values()]
                stable = all(len(set(x[2] for x in v)) == 1 for v in loc.values())
                gens = all(len(set(x[3] for x in v)) == 1 for v in loc.values())
                unique = len(set(sids)) == len(sids)
                created_old = sum(len(v) for k, v in sites_n.items() if k in loc)
                row += ['local_sites=%d' % len(loc), 'old_creations=%d' % created_old,
                        'new_creations=%d' % sum(new_per_site), 'one_new_per_site=%s' % all(n == 1 for n in new_per_site),
                        'sid_stable=%s' % stable, 'gen_stable=%s' % gens, 'sids_unique=%s' % unique,
                        'rc=%d' % rb[0]]
            row += ['%s:neutral=%s,reuse_mac_same=%s' % (mname, neutral, same)]
        print(' '.join(row))
    for x in glob.glob(W + '/*'): os.remove(x)
    os.rmdir(W)

main()
