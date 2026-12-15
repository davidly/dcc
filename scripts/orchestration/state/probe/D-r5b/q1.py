#!/usr/bin/env python3
"""Q1: position identity. usage: q1.py probes | census [N]"""
import os, re, subprocess, sys, collections

WT = '/home/dave/dcc-wt/d-r5'
PR = '/home/dave/dcc-plan/probe/D-r5b'
KV = re.compile(r'(\w+)=(\S*)')


def trace(path, cwd):
    env = dict(os.environ, DCC_D5='1')
    out = PR + '/o/x.mac'
    p = subprocess.run([WT + '/dcc', path, '-o', out], cwd=cwd, env=env,
                       capture_output=True, text=True, timeout=120)
    ev = []
    for ln in p.stderr.splitlines():
        if ln.startswith('D5'):
            d = dict(KV.findall(ln))
            d['k'] = ln[:3]
            ev.append(d)
    return p.returncode, ev, p.stderr


def analyse(label, ev, verbose):
    viol = collections.Counter()
    notes = []
    by_fn = collections.defaultdict(list)
    for e in ev:
        by_fn[e.get('fn', '?')].append(e)
    pos_fn = collections.defaultdict(set)
    nfn = 0
    for fn, es in by_fn.items():
        nfn += 1
        names_at = collections.defaultdict(set)
        decl_at = collections.defaultdict(set)
        decl_pass = collections.defaultdict(lambda: collections.defaultdict(set))
        gens = {}
        id_by_arena = collections.defaultdict(dict)
        for e in es:
            if e['k'] == 'D5G':
                gens[e['pass']] = (e['gen'], e['len'], e['lab'])
            elif e['k'] == 'D5I':
                names_at[e['pos']].add(e['name'])
                pos_fn[e['pos']].add(fn)
                id_by_arena[e['tag']].setdefault(e['pos'], set()).add(e['name'])
                gens.setdefault('gen_seen_%s' % e['pass'], set()).add(e['gen'])
            elif e['k'] == 'D5D' and e['mode'] != '9':
                decl_at[e['pos']].add(e['name'])
                names_at[e['pos']].add(e['name'])
                pos_fn[e['pos']].add(fn)
                key = 'scan' if e['pass'] in ('1', '2') else 'real'
                decl_pass[e['pass']][e['ctx'] + ':' + e['sm']].add((e['pos'], e['name']))
                if 'gen' in e:
                    gens.setdefault('gen_seen_%s' % e['pass'], set()).add(e['gen'])
        # (1) pos -> one spelling across all arenas and passes (declarators and uses)
        # a declarator and an ident at the same pos is expected only if same name
        for pos, ns in names_at.items():
            if len(ns) > 1:
                viol['pos_has_multiple_names'] += 1
                notes.append((fn, 'MULTI', pos, sorted(ns)))
        for pos, ns in decl_at.items():
            if len(ns) > 1:
                viol['declarator_pos_not_unique'] += 1
        # (2) generation (buffer identity) constant from pass 1 on
        seen = set()
        for p in ('1', '2', '3'):
            seen |= gens.get('gen_seen_%s' % p, set())
        if len(seen) > 1:
            viol['src_generation_changed_after_pass1'] += 1
            notes.append((fn, 'GEN', sorted(seen)))
        if '1' in gens and '3' in gens and gens['1'][1] != gens['3'][1]:
            viol['src_len_changed_pass1_to_3'] += 1
            notes.append((fn, 'LEN', gens['1'], gens['3']))
        # (3) declarator sets across passes
        s1 = decl_pass.get('1', {}).get('top:0', set()) | decl_pass.get('1', {}).get('scandecl:2', set())
        s2 = decl_pass.get('2', {}).get('top:0', set()) | decl_pass.get('2', {}).get('scandecl:2', set())
        s3 = (decl_pass.get('3', {}).get('top:0', set()) | decl_pass.get('3', {}).get('replay:0', set())
              | decl_pass.get('3', {}).get('bind:0', set()))
        if s1 != s2:
            viol['declarator_set_scan1_ne_scan2'] += 1
            notes.append((fn, 'D12', sorted(s1 ^ s2)[:4]))
        if s2 != s3:
            viol['declarator_set_scan2_ne_real'] += 1
            notes.append((fn, 'D23', sorted(s2 ^ s3)[:4]))
        # (4) identifier (pos,name) agreement between arenas (equal where both saw the pos)
        arenas = list(id_by_arena)
        for i in range(len(arenas)):
            for j in range(i + 1, len(arenas)):
                a, b = id_by_arena[arenas[i]], id_by_arena[arenas[j]]
                for pos in set(a) & set(b):
                    if a[pos] != b[pos]:
                        viol['ident_name_differs_between_arenas'] += 1
                        notes.append((fn, 'ARENA', arenas[i], arenas[j], pos, sorted(a[pos]), sorted(b[pos])))
        # (5) idents seen in real arena must also be a subset-by-pos of what any scan saw, when the scan arena
        # covers that statement; report coverage not violations
        real = id_by_arena.get('real', {})
        scan = id_by_arena.get('scan', {})
        viol['real_idents'] += len(real)
        viol['real_idents_also_in_scan'] += len(set(real) & set(scan))
    # (6) same pos in two different functions
    for pos, fns in pos_fn.items():
        if len(fns) > 1:
            viol['pos_in_two_functions'] += 1
            notes.append(('-', 'XFN', pos, sorted(fns)))
    return nfn, viol, notes


def main():
    mode = sys.argv[1]
    tot = collections.Counter()
    allnotes = []
    if mode == 'probes':
        files = sorted(f for f in os.listdir(PR) if re.match(r'p\d\d\.c$', f))
        for f in files:
            rc, ev, err = trace(PR + '/' + f, PR)
            nfn, viol, notes = analyse(f, ev, True)
            print(f, 'rc', rc, 'events', len(ev), 'fns', nfn,
                  {k: v for k, v in viol.items() if not k.startswith('real_')})
            for n in notes[:6]:
                print('    ', n)
            tot.update(viol)
    else:
        n = int(sys.argv[2]) if len(sys.argv) > 2 else 300
        allt = sorted(x[:-2] for x in os.listdir(WT + '/tests') if x.endswith('.c'))
        focus = 'tforsco tmirfix tfshome tenumsh2 tenumshd tforinit tblkhide tvacur4'.split()
        step = max(1, len(allt) // n)
        names = focus + [t for t in allt[::step][:n] if t not in focus]
        nf = 0
        for t in names:
            rc, ev, err = trace('tests/%s.c' % t, WT)
            if rc != 0:
                continue
            nfn, viol, notes = analyse(t, ev, False)
            nf += nfn
            tot.update(viol)
            for x in notes:
                allnotes.append((t,) + x)
        print('functions', nf)
    print('TOTAL', dict(tot))
    kinds = collections.Counter(x[2] if len(x) > 2 else '?' for x in allnotes)
    print('note kinds', dict(kinds))
    for x in allnotes[:25]:
        print('  ', x)


main()
