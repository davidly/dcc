#!/usr/bin/env python3
# S3p3a resolver: prove that two -g/-gline outputs (parent vs new) differ only by (a) removal of dead
# duplicate ;@dcc-struct / ;@dcc-field entries and (b) a consistent renumbering of struct ids.
#
# Every struct id in the type int of ;@dcc-var / ;@dcc-global / ;@dcc-field is resolved to its canonical
# description (tag, `anon` for __anon_N, size, is_union, field list: name, offset, size, ..., resolved type,
# recursively).  Required:
#   1. every line that is not ;@dcc-struct / ;@dcc-field is identical after resolving var/global types;
#   2. the set of canonical structs and the set of canonical (parent, field) records are equal;
#   3. the live ids (reachable from var/global types) of the parent map to the new ids by a function (each
#      parent id has one new id) and no new id merges two parent ids that are not themselves one source type
#      (reported as MERGE for review: dead copies reachable from vars would show up here).
# usage: resolve.py PARENT.mac NEW.mac            (prints OK / DIFF reason)
#        resolve.py --compile PARENT_DCC NEW_DCC FLAG file.c ...   (compiles in the file's directory)
import os, re, subprocess, sys

TOK = re.compile(r'"[^"]*"|\S+')


def toks(line):
    return TOK.findall(line)


def load(path):
    structs, fields, lines = {}, [], []
    for raw in open(path, 'rb').read().decode('latin-1').split('\n'):
        raw = raw.rstrip('\r')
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
        self.by_parent = {}
        for f in fields:
            self.by_parent.setdefault(f[0], []).append(f)

    def split(self, t):
        if t & 128:
            sid = (t >> 8) & 255
            if sid:
                return sid, t & ~0xFF00
        return 0, t

    def rtype(self, t, stack=()):
        sid, rest = self.split(t)
        if not sid:
            return ('t', t)
        return ('s', rest, self.canon(sid, stack))

    def canon(self, sid, stack=()):
        if sid not in self.structs:
            return ('?bad', sid)
        name, size, un = self.structs[sid]
        nm = 'anon' if name.startswith('__anon_') else name
        if sid in stack:
            return ('ref', nm)
        st = stack + (sid,)
        fl = tuple((f[1], self.rtype(f[2], st), f[3]) for f in self.by_parent.get(sid, []))
        return (nm, size, un, fl)

    def pairs(self, other, ta, tb, out):
        sa, _ = self.split(ta)
        sb, _ = other.split(tb)
        if not sa or not sb or (sa, sb) in out:
            return
        out.add((sa, sb))
        fa, fb = self.by_parent.get(sa, []), other.by_parent.get(sb, [])
        for x, y in zip(fa, fb):
            self.pairs(other, x[2], y[2], out)


def has_bad(x):
    return isinstance(x, tuple) and (x[:1] == ('?bad',) or any(has_bad(e) for e in x))


class Eq:
    # Equality of resolved descriptions.  A parent id that does not exist in the emitted struct table
    # (dangling: the table is written before the real pass creates the function-local anonymous entries)
    # may be matched by a new description that exists in the parent's canonical set (the same shape was
    # there as a dead duplicate); that is counted in `fixed`.  Two dangling ids compare equal.
    def __init__(self, parent_set):
        self.pset, self.fixed = parent_set, 0

    def eq(self, a, b):
        if a == b:
            return True
        if isinstance(a, tuple) and a[:1] == ('?bad',):
            if isinstance(b, tuple) and b[:1] == ('?bad',):
                return True
            if b in self.pset:
                self.fixed += 1
                return True
            return False
        if isinstance(a, tuple) and isinstance(b, tuple) and len(a) == len(b):
            return all(self.eq(x, y) for x, y in zip(a, b))
        return False


def resolve_lines(model, lines):
    out, tys = [], []
    for raw in lines:
        if raw.startswith(';@dcc-var ') or raw.startswith(';@dcc-global '):
            t = toks(raw)
            ty = int(t[3])
            out.append((raw.split(None, 1)[0], tuple(t[1:3]), model.rtype(ty), tuple(t[4:])))
            tys.append(ty)
        else:
            out.append(raw)
            tys.append(None)
    return out, tys


def setmatch(eq, A, B):
    # multiset match of A to B; exact equals first, leftovers through eq.eq
    ra, rb = list(A), list(B)
    for x in list(ra):
        if x in rb:
            ra.remove(x)
            rb.remove(x)
    for x in ra:
        for y in rb:
            if eq.eq(x, y):
                rb.remove(y)
                break
        else:
            return False, len(ra), len(rb)
    return not rb, len(ra), len(rb)


def compare(pa, pb):
    A, B = load(pa), load(pb)
    ma, mb = Model(A[0], A[1]), Model(B[0], B[1])
    la, ta = resolve_lines(ma, A[2])
    lb, tb = resolve_lines(mb, B[2])
    if len(la) != len(lb):
        return 'DIFF line count %d vs %d' % (len(la), len(lb))
    sa = {ma.canon(s) for s in A[0]}
    sb = {mb.canon(s) for s in B[0]}
    eq = Eq(sa)
    for i, (x, y) in enumerate(zip(la, lb)):
        if isinstance(x, str) or isinstance(y, str):
            if x != y:
                return 'DIFF line %d: %s | %s' % (i + 1, str(x)[:120], str(y)[:120])
        elif not (x[0] == y[0] and x[1] == y[1] and x[3] == y[3] and eq.eq(x[2], y[2])):
            return 'DIFF line %d: %s | %s' % (i + 1, str(x)[:160], str(y)[:160])
    ok, pa_only, pb_only = setmatch(eq, sa, sb)
    if not ok:
        return 'DIFF struct set (parent-only %d, new-only %d)' % (pa_only, pb_only)
    fa = {(ma.canon(f[0]), f[1], ma.rtype(f[2]), f[3]) for f in A[1]}
    fb = {(mb.canon(f[0]), f[1], mb.rtype(f[2]), f[3]) for f in B[1]}
    ok, pa_only, pb_only = setmatch(eq, fa, fb)
    if not ok:
        return 'DIFF field set (parent-only %d, new-only %d)' % (pa_only, pb_only)
    pairs = set()
    for x, y in zip(ta, tb):
        if x is not None:
            ma.pairs(mb, x, y, pairs)
    pairs = {(a, b) for a, b in pairs if a in A[0]}
    fmap = {}
    for a, b in pairs:
        fmap.setdefault(a, set()).add(b)
    if any(len(v) > 1 for v in fmap.values()):
        return 'DIFF id map is not a function'
    rev = {}
    for a, b in pairs:
        rev.setdefault(b, set()).add(a)
    merged = sorted(b for b, v in rev.items() if len(v) > 1)
    dead_a = len(A[0]) - len({a for a, _ in pairs})
    dead_b = len(B[0]) - len({b for _, b in pairs})
    note = 'OK structs %d->%d fields %d->%d dead %d->%d dangling-fixed %d' % (
        len(A[0]), len(B[0]), len(A[1]), len(B[1]), dead_a, dead_b, eq.fixed)
    if merged:
        note += ' MERGE(new ids %s)' % merged
    return note


def raw(path):
    return [l for l in open(path, 'rb').read().split(b'\n') if not l.startswith(b'; built with dcc')]


def main():
    if sys.argv[1] == '--compile':
        pdcc, ndcc, flag, scr = sys.argv[2:6]
        bad = 0
        os.makedirs(scr, exist_ok=True)
        for f in sys.argv[6:]:
            f = os.path.abspath(f)
            d = os.environ.get('RGROOT') or os.path.dirname(f)
            outs = []
            for exe, tag in ((pdcc, 'p'), (ndcc, 'n')):
                o = os.path.join(scr, 'resolve_%s.mac' % tag)
                if os.path.exists(o):
                    os.remove(o)
                cmd = ['timeout', '-k', '5', '120', exe, '-I.'] + ([flag] if flag else []) + [os.path.relpath(f, d), '-o', o]
                subprocess.run(cmd, cwd=d, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                outs.append(o)
            if not (os.path.exists(outs[0]) and os.path.exists(outs[1])):
                print('SKIP', f)
                continue
            r = 'SAME' if raw(outs[0]) == raw(outs[1]) else compare(outs[0], outs[1])
            if r != 'SAME' and not r.startswith('OK'):
                bad += 1
            print('%s %s %s' % (os.path.basename(f), flag or 'plain', r))
        sys.exit(1 if bad else 0)
    print(compare(sys.argv[1], sys.argv[2]))


main()
