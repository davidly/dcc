#!/usr/bin/env python3
# Q4: label consumption per scan, and scan2-skip (with label compensation) vs baseline MAC.
import os, re, subprocess, sys, collections
WT = '/home/dave/dcc-wt/d-r5'
OUT = '/home/dave/dcc-plan/probe/D-r5b/o'
G = re.compile(r'^D5G fn=(\S+) pass=(-?\d+) gen=\d+ len=\d+ posi=\d+ lab=(\d+)')

def run(path, env_extra, out):
    env = dict(os.environ); env.update(env_extra)
    p = subprocess.run([WT + '/dcc'] + os.environ.get('FLAGS', '').split() + [path, '-o', out], cwd=WT, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=120)
    return p.returncode, p.stderr

def main():
    mode = sys.argv[1]
    allt = sorted(x[:-2] for x in os.listdir(WT + '/tests') if x.endswith('.c'))
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 300
    stats = collections.Counter(); bad = []
    for t in allt[:n]:
        src = 'tests/%s.c' % t
        if mode == 'labels':
            rc, err = run(src, {'DCC_D5': '1'}, OUT + '/q4a.mac')
            labs = collections.defaultdict(dict)
            for ln in err.splitlines():
                m = G.match(ln)
                if m:
                    labs[m.group(1)][int(m.group(2))] = int(m.group(3))
            for fn, d in labs.items():
                if 1 in d and 2 in d and 3 in d:
                    s1 = d[2] - d[1]; s2 = d[3] - d[2]
                    stats['fn'] += 1
                    if s1: stats['scan1_alloc'] += 1
                    if s2: stats['scan2_alloc'] += 1
                    if s1 != s2:
                        stats['s1!=s2'] += 1; bad.append((t, fn, s1, s2))
        else:
            rc1, e1 = run(src, {}, OUT + '/q4b.mac')
            rc2, e2 = run(src, {'DCC_D5_NS2': '1', 'DCC_D5_NS2L': '1', 'DCC_D5_NS2T': os.environ.get('NS2T', '1')}, OUT + '/q4c.mac')
            a = open(OUT + '/q4b.mac', 'rb').read() if os.path.exists(OUT + '/q4b.mac') else b''
            b = open(OUT + '/q4c.mac', 'rb').read() if os.path.exists(OUT + '/q4c.mac') else b''
            stats['files'] += 1
            if a == b and rc1 == rc2 and e1 == e2: stats['identical'] += 1
            else:
                stats['differ'] += 1; bad.append((t, rc1, rc2, a == b, e1 == e2))
            for f in ('q4b.mac', 'q4c.mac'):
                try: os.remove(OUT + '/' + f)
                except OSError: pass
    print(dict(stats))
    for b in bad[:40]: print(b)

main()
