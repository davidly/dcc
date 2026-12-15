#!/usr/bin/env python3
# S3p3a premise proof: run an instrumented PARENT compiler (DCC_S3A=1 prints one S3A-UFN line per
# ast_unique_field_by_name call: matches total, matches that belong to a function-local anonymous struct,
# outcome) over files in several modes and report every call that touches a local-anon field.
# Premise: every such call is 'ambig' in the parent.
# usage: ufn.py COMPILER_WT scratchdir files-or-dirs...      (env JOBS, MODES="plain:|g:-g|...")
import os, re, subprocess, sys, collections, glob, hashlib
from concurrent.futures import ThreadPoolExecutor

WT = sys.argv[1]
SCR = sys.argv[2]
files = []
for a in sys.argv[3:]:
    if os.path.isdir(a):
        files += sorted(glob.glob(a + '/*.c'))
    else:
        files.append(a)
MODES = [m.split(':', 1) for m in os.environ.get('MODES', 'plain:|g:-g|gline:-gline|stk:-fstack-check|nonarrow:-fno-narrow').split('|')]
L = re.compile(r'^S3A-UFN fn=(\S*) name=(\S+) total=(\d+) loc=(\d+) res=(\w+)')
U = re.compile(r'^S3A-UNST (read|final) name=(\S+) kind=(\d) flag=(\d)')
N = re.compile(r'^S3A-NOTE name=(\S+) kind=(\d) new=(\d) prev=(\w+) cur=(\w+)')
os.makedirs(SCR, exist_ok=True)

def one(job):
    path, (mname, flag) = job
    env = dict(os.environ); env['DCC_S3A'] = '1'
    out = os.path.join(SCR, 'u_%s.mac' % hashlib.md5((path + mname).encode()).hexdigest()[:10])
    cmd = ['timeout', '-k', '5', '60', WT + '/dcc'] + ([flag] if flag else []) + [path, '-o', out]
    try:
        p = subprocess.run(cmd, cwd=os.path.dirname(path) or '.', env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    except Exception:
        return path, mname, [], [], []
    try: os.remove(out)
    except OSError: pass
    return path, mname, [L.match(l).groups() for l in p.stderr.splitlines() if l.startswith('S3A-UFN ')], \
        [U.match(l).groups() for l in p.stderr.splitlines() if l.startswith('S3A-UNST ')], \
        [N.match(l).groups() for l in p.stderr.splitlines() if l.startswith('S3A-NOTE ')]

def main():
    tot = collections.Counter()
    bad = []
    withloc = collections.Counter()
    mintotal = [10 ** 6]
    jobs = [(f, m) for f in files for m in MODES]
    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '8'))) as ex:
        for path, mname, rows, unst, notes in ex.map(one, jobs):
            tot['runs'] += 1
            renoted = set()
            for name, kind, isnew, prev, cur in notes:
                if isnew == '0':
                    renoted.add(name)
                    tot['renote_' + ('equal' if prev == cur else 'differs')] += 1
                    if prev == cur:
                        bad.append((path, mname, 'RENOTE-EQUAL', name, prev, cur))
            for when, name, kind, flag in unst:
                tot['unst_%s_kind%s_flag%s' % (when, kind, flag)] += 1
                if (name in renoted) != (flag == '1'):
                    bad.append((path, mname, 'UNST', when, name, kind, flag, name in renoted))
            for fn, name, total, loc, res in rows:
                tot['calls'] += 1
                tot['res:' + res] += 1
                if int(loc) > 0:
                    tot['calls_with_local_anon_match'] += 1
                    mintotal[0] = min(mintotal[0], int(total))
                    withloc[(os.path.basename(path), mname)] += 1
                    if res != 'ambig':
                        bad.append((path, mname, fn, name, total, loc, res))
    print('TOTAL', dict(tot))
    print('files with a local-anon matching call:', len(set(k[0] for k in withloc)))
    print('min total matches over calls touching a local-anon field:', mintotal[0])
    print('VIOLATIONS (call with local-anon match that is not ambiguous in the parent):', len(bad))
    for b in bad[:40]:
        print('  ', b)

main()
