#!/usr/bin/env python3
"""D-r5 experiment driver: compile a test list with DCC_D5 tracing and
analyse builds per arena, declarator agreement scan-vs-real, census."""
import os, re, subprocess, sys, collections, json

WT = '/home/dave/dcc-wt/d-r5'
OUT = '/home/dave/dcc-plan/probe/D-r5/o'
FOCUS = 'tforsco tmirfix tfshome tenumsh2 tenumshd tforinit tblkhide tvacur4'.split()
KV = re.compile(r'(\w+)=(\S*)')


def run(name, env_extra):
    env = dict(os.environ)
    env.update(env_extra)
    out = os.path.join(OUT, 'x.mac')
    p = subprocess.run([WT + '/dcc', 'tests/%s.c' % name, '-o', out], cwd=WT,
                       env=env, capture_output=True, text=True, timeout=120)
    asm = open(out, 'rb').read() if os.path.exists(out) and p.returncode == 0 else None
    return p.returncode, asm, p.stderr


def parse(stderr):
    ev = []
    for ln in stderr.splitlines():
        if ln.startswith('D5'):
            d = dict(KV.findall(ln))
            d['k'] = ln[:3]
            ev.append(d)
    return ev


def pick(n):
    allt = sorted(f[:-2] for f in os.listdir(WT + '/tests') if f.endswith('.c'))
    step = max(1, len(allt) // n)
    cand = [t for t in allt[::step] if t not in FOCUS][:n]
    return FOCUS + cand


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    names = pick(n)
    agg = collections.Counter()
    builds = collections.Counter()
    idev = collections.Counter()
    idist = collections.defaultdict(set)
    guess_tags = collections.defaultdict(set)
    nfun = 0
    mism = collections.Counter()
    mism_ex = {}
    f12 = collections.Counter()
    ns2_diff = []
    neut_bad = []
    ok = 0
    narr_mult = collections.Counter()
    for t in names:
        rc0, a0, _ = run(t, {})
        rc1, a1, err = run(t, {'DCC_D5': '1'})
        if rc0 != 0 or rc1 != 0:
            agg['compile_fail'] += 1
            continue
        ok += 1
        if a0 != a1:
            neut_bad.append(t)
        rc2, a2, _ = run(t, {'DCC_D5_NS2': '1'})
        if rc2 != 0 or a2 != a0:
            ns2_diff.append((t, rc2))
        ev = parse(err)
        fns = collections.defaultdict(lambda: collections.defaultdict(list))
        for e in ev:
            fns[e.get('fn', '?')][e['k']].append(e)
        for fn, kinds in fns.items():
            nfun += 1
            for b in kinds.get('D5B', []):
                builds[b['tag']] += 1
            if kinds.get('D5F'):
                f = kinds['D5F'][0]
                f12['scan1==scan2' if f['scan1'] == f['scan2'] else 'scan1!=scan2'] += 1
            for i in kinds.get('D5I', []):
                tag = i['tag']
                if tag in ('narr_a', 'narr_s', 'narr_f'):
                    pass
                key = (t, fn, i['pos'], i['name'])
                idev[tag] += 1
                idist[tag].add(key)
                guessed = (i['sym'] == '0') or (i['hid'] == '1')
                bound = i['did'] not in ('0', '')
                if guessed and not bound:
                    guess_tags[key].add(tag)
            # declarator shadow check
            scan = {1: collections.defaultdict(set), 2: collections.defaultdict(set)}
            real = collections.defaultdict(set)
            bind = {}
            repl = {}
            for d in kinds.get('D5D', []):
                if d['status'] != '0':
                    continue
                attr = (d['type'], d['bytes'], d['nk'], d['fold'], d['prune'], d['arr'])
                key = (d['pos'], d['name'])
                ps = int(d['pass'])
                if ps in (1, 2):
                    if d['ctx'] == 'top' or (d['ctx'] == 'scandecl' and d['sm'] == '2'):
                        scan[ps][key].add(attr)
                elif ps == 3:
                    if d['ctx'] == 'bind':
                        bind[key] = attr
                    if d['ctx'] == 'top' or (d['ctx'] == 'replay' and d['sm'] == '0'):
                        real[key].add(attr)
                    if d['ctx'] == 'replay' and d['sm'] == '0':
                        repl[key] = attr
            def cmp(a, b, label):
                for k in set(a) | set(b):
                    if k[0] == '0':
                        continue
                    if k not in a:
                        mism[label + ':only_in_2nd'] += 1
                        mism_ex.setdefault(label + ':only_in_2nd', (t, fn, k))
                    elif k not in b:
                        mism[label + ':only_in_1st'] += 1
                        mism_ex.setdefault(label + ':only_in_1st', (t, fn, k))
                    elif a[k] != b[k]:
                        names_ = ['type', 'bytes', 'nk', 'fold', 'prune', 'arr']
                        x = sorted(a[k])[0]
                        y = sorted(b[k])[0]
                        for idx, nm in enumerate(names_):
                            if x[idx] != y[idx]:
                                mism[label + ':diff_' + nm] += 1
                                mism_ex.setdefault(label + ':diff_' + nm, (t, fn, k, x, y))
                    else:
                        mism[label + ':agree'] += 1
            cmp(scan[1], scan[2], 'scan1_vs_scan2')
            cmp(scan[2], real, 'scan2_vs_real')
            cmp({k: {v} for k, v in bind.items()}, {k: {v} for k, v in repl.items()}, 'bind_vs_replay')
            for k in real:
                pass
    print('files ok', ok, 'functions', nfun, 'neutrality mismatches', neut_bad)
    print('no-scan2 output differs in', ns2_diff)
    print('builds by tag', dict(builds))
    print('ident read events by tag', dict(idev))
    print('distinct idents by tag', {k: len(v) for k, v in idist.items()})
    print('scan1/scan2 frame', dict(f12))
    print('shadow mismatches', dict(mism))
    for k, v in sorted(mism_ex.items()):
        print('  ex', k, v)
    # census: distinct guessed (non-bound) idents by tag-set
    cen = collections.Counter()
    for key, tags in guess_tags.items():
        cen[tuple(sorted(tags))] += 1
    print('distinct guessed-unbound idents by tag set:')
    for k, v in cen.most_common():
        print('  ', v, k)
    print('distinct guessed-unbound idents total', len(guess_tags))
    print('distinct guessed-unbound idents never real-bound-covered by tag:',
          collections.Counter(t for tags in guess_tags.values() for t in tags))


main()
