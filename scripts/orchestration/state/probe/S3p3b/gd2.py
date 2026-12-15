#!/usr/bin/env python3
"""S3p3b -g/-gline resolver: parent vs new MAC may differ ONLY by
  (a) exact-duplicate ;@dcc-field records inside one struct (fewer copies, still >= 2 when it was >= 2), and
  (b) the struct-id renumbering / dead anonymous copies that S3p3a removes (struct and field SETS equal after resolving).
Every struct id in the type int of ;@dcc-var/global/field is resolved to (tag|anon, size, union, field list with exact
duplicates folded); all other lines must be byte-identical.  Duplicate counts are reported per struct canon.
usage: gd2.py RGROOT PARENT_DCC NEW_DCC FLAG file.c ...   (files relative to RGROOT; compiles with -I.)
"""
import os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

TOK = re.compile(r'"[^"]*"|\S+')


def toks(line):
    return TOK.findall(line)


def load(path):
    structs, fields, lines = {}, [], []
    for raw in open(path, 'rb').read().decode('latin-1').split('\n'):
        if raw.startswith(';@dcc-struct '):
            t = toks(raw)
            structs[int(t[1])] = (t[4].strip('"'), int(t[2]), int(t[3]))
        elif raw.startswith(';@dcc-field '):
            t = toks(raw)
            fields.append((int(t[1]), t[2], int(t[3]), tuple(t[4:])))
        elif raw.startswith('; built with dcc'):
            continue
        else:
            lines.append(raw)
    return structs, fields, lines


class Model:
    def __init__(self, structs, fields):
        self.structs, self.fields = structs, fields
        self.by = {}
        for f in fields:
            self.by.setdefault(f[0], []).append(f)

    def split(self, t):
        if t & 128:
            sid = (t >> 8) & 255
            if sid:
                return sid, t & ~0xFF00
        return 0, t

    def rtype(self, t, stack=()):
        sid, rest = self.split(t)
        return ('t', t) if not sid else ('s', rest, self.canon(sid, stack))

    def canon(self, sid, stack=()):
        if sid not in self.structs:
            return ('?bad', sid)
        name, size, un = self.structs[sid]
        nm = 'anon' if name.startswith('__anon_') else name
        if sid in stack:
            return ('ref', nm)
        st = stack + (sid,)
        fl = []
        for f in self.by.get(sid, []):
            r = (f[1], self.rtype(f[2], st), f[3])
            if r not in fl:
                fl.append(r)
        return (nm, size, un, tuple(fl))

    def dups(self, sid):
        n = len(self.by.get(sid, []))
        return n - len({(f[1], f[2], f[3]) for f in self.by.get(sid, [])})


class Eq:
    # a parent id missing from the emitted struct table (function-local anonymous entries are created after the table is
    # written) may match a new description that exists in the parent's canonical set
    def __init__(self, pset):
        self.pset = pset

    def eq(self, a, b):
        if a == b:
            return True
        if isinstance(a, tuple) and a[:1] == ('?bad',):
            return (isinstance(b, tuple) and b[:1] == ('?bad',)) or b in self.pset
        if isinstance(a, tuple) and isinstance(b, tuple) and len(a) == len(b):
            return all(self.eq(x, y) for x, y in zip(a, b))
        return False


def copymax(m, structs):
    # canon -> largest number of exact copies of any one field record in a struct of that canon
    out = {}
    for s in structs:
        cnt = {}
        for f in m.by.get(s, []):
            k = (f[1], f[2], f[3])
            cnt[k] = cnt.get(k, 0) + 1
        c = m.canon(s)
        out[c] = max(out.get(c, 0), max(cnt.values()) if cnt else 0)
    return out


def compare(pa, pb):
    A, B = load(pa), load(pb)
    ma, mb = Model(A[0], A[1]), Model(B[0], B[1])
    if len(A[2]) != len(B[2]):
        return 'DIFF line count %d vs %d' % (len(A[2]), len(B[2]))
    sa = {ma.canon(s) for s in A[0]}
    sb = {mb.canon(s) for s in B[0]}
    eqr = Eq(sa)
    for i, (x, y) in enumerate(zip(A[2], B[2])):
        if x.startswith((';@dcc-var ', ';@dcc-global ')):
            tx, ty = toks(x), toks(y)
            if not (tx[:3] == ty[:3] and tx[4:] == ty[4:] and eqr.eq(ma.rtype(int(tx[3])), mb.rtype(int(ty[3])))):
                return 'DIFF line %d: %s | %s' % (i + 1, x[:120], y[:120])
        elif x != y:
            return 'DIFF line %d: %s | %s' % (i + 1, x[:120], y[:120])
    # canonical structs of the parent not present in new (or vice versa), ignoring dangling ids
    oa = {c for c in sa if c not in sb and not any(eqr.eq(c, d) for d in sb)}
    ob = {c for c in sb if c not in sa and not any(eqr.eq(d, c) for d in sa)}
    if oa or ob:
        return 'DIFF struct set (parent-only %d, new-only %d)' % (len(oa), len(ob))
    fa = {(ma.canon(f[0]), f[1], ma.rtype(f[2]), f[3]) for f in A[1]}
    fb = {(mb.canon(f[0]), f[1], mb.rtype(f[2]), f[3]) for f in B[1]}
    fo = [x for x in fa - fb if not any(eqr.eq(x, y) for y in fb - fa)]
    go = [y for y in fb - fa if not any(eqr.eq(x, y) for x in fa - fb)]
    if fo or go:
        return 'DIFF field set (parent-only %d, new-only %d)' % (len(fo), len(go))
    da = sum(ma.dups(s) for s in A[0])
    db = sum(mb.dups(s) for s in B[0])
    pm, nm = copymax(ma, A[0]), copymax(mb, B[0])
    bad = [c[0] for c, v in pm.items() if v >= 2 and nm.get(c, 0) < 2]
    if bad:
        return 'DIFF duplicate copies fell below 2 for %s' % bad
    return 'OK structs %d->%d fields %d->%d dupfields %d->%d' % (len(A[0]), len(B[0]), len(A[1]), len(B[1]), da, db)


def one(job):
    root, pd, nd, flag, f, w = job
    outs = []
    for exe, tag in ((pd, 'p'), (nd, 'n')):
        o = os.path.join(w, '%s.%s.%s.mac' % (os.path.basename(f), flag.strip('-') or 'plain', tag))
        if os.path.exists(o):
            os.remove(o)
        subprocess.run(['timeout', '-k', '5', '120', exe, '-I.'] + ([flag] if flag else []) + [f, '-o', o], cwd=root,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        outs.append(o)
    if not all(os.path.exists(o) for o in outs):
        return f, flag, 'SKIP'
    r = compare(*outs)
    for o in outs:
        os.remove(o)
    return f, flag, r


def main():
    root, pd, nd, flag = sys.argv[1:5]
    w = '/home/dave/dcc-plan/probe/S3p3b/w-run'
    os.makedirs(w, exist_ok=True)
    bad = 0
    with ThreadPoolExecutor(4) as ex:
        for f, fl, r in ex.map(one, [(root, pd, nd, flag, f, w) for f in sys.argv[5:]]):
            if not r.startswith('OK'):
                bad += 1
            print(f, fl or 'plain', r)
    print('bad', bad)
    sys.exit(1 if bad else 0)


main()
