#!/usr/bin/env python3
"""gen4.py OUTDIR N SEED [mode] : independent random generator of valid programs with loop-header object merges
next to hiding declarations of every kind (reviewer's own, not the author's hunt4.py).

Programs use a tiny name pool so declarations hide each other constantly.  Statements: blocks, if/else, switch,
forward goto/labels, while / do-while / for (non-constant and constant trip, for-init hiders), break/continue, and
declarations of every kind (see KINDS).  mode: plain (default) | long (hider names 28..63 chars) | dead (code after
return/goto/break) | inl (inline helpers)
"""
import os, random
import sys
from pathlib import Path

POOL = ["a", "b", "c", "d", "e"]

HDR = """\
struct S { int x; int y; };
union U { int i; char c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vs;
int fnh(int v) { return v + 1; }
static inline int inl1(int v) { return v * 2 + 1; }
static int inl2(int v) { int t = v + 1; return t; }
"""

# kind -> (decl template, use template list, assign template or None, can_const_init)
# {n} the name, {u} a unique number
KINDS = {
    "int": ("int {n} = {i};", ["acc += {n};", "{n} = {n} + 1;", "{n}++;"]),
    "char": ("char {n} = {i};", ["acc += {n};", "{n}++;"]),
    "long": ("long {n} = {i};", ["acc += (int){n};", "{n} += 2;"]),
    "uint": ("unsigned {n} = {i};", ["acc += (int){n};", "{n}++;"]),
    "short": ("short {n} = {i};", ["acc += {n};", "{n} -= 1;"]),
    "ptr": ("int *{n} = g + {i};", ["acc += *{n};", "{n} = g + 2;", "{n}++;"]),
    "cptr": ("char *{n} = (char *)g;", ["acc += *{n};", "{n}++;"]),
    "arr": ("int {n}[4] = { {i}, 2, 3, 4 };", ["acc += {n}[1];", "{n}[2] = acc;"]),
    "arr0": ("int {n}[3];", ["{n}[1] = acc;", "acc += {n}[1];"]),
    "carr": ("char {n}[4] = \"abc\";", ["acc += {n}[1];"]),
    "vla": ("int {n}[NVLA];", ["{n}[0] = acc;", "acc += {n}[0];"]),
    "vol": ("volatile int {n} = {i};", ["acc += {n};", "{n} = {n} + 1;"]),
    "cnst": ("const int {n} = {i};", ["acc += {n};"]),
    "flt": ("float {n} = {i}.5f;", ["acc += (int){n};", "{n} = {n} + 1.5f;"]),
    "st": ("struct S {n} = { {i}, 2 };", ["acc += {n}.x;", "{n}.y = acc;"]),
    "un": ("union U {n}; ", ["{n}.i = acc;", "acc += {n}.c[0];"]),
    "stp": ("struct S *{n} = 0;", ["{n} = 0;"]),
    "stat": ("static int {n} = {i};", ["acc += {n};", "{n}++;"]),
    "stata": ("static int {n}[2] = { 1, 2 };", ["acc += {n}[1];"]),
    "stats": ("static struct S {n} = { 1, 2 };", ["acc += {n}.x;"]),
    "statp": ("static int *{n};", ["{n} = g;"]),
    "fp": ("int (*{n})(int) = fnh;", ["acc += {n}(1);"]),
    "rp": ("int (*{n})[4] = garr;", ["acc += (*{n})[1];", "{n}++;"]),
    "pv": ("volatile int *{n} = &vs;", ["acc += *{n};"]),
    "pvol": ("int *volatile {n} = g;", ["acc += *{n};"]),
    "vst": ("volatile struct S {n} = { {i}, 2 };", ["acc += {n}.x;"]),
    "anon": ("struct { int q; } {n} = { {i} };", ["acc += {n}.q;"]),
    "anonu": ("union { int q; char c; } {n} = { {i} };", ["acc += {n}.q;"]),
    "enum1": ("enum { Q{u} = 4 } {n} = Q{u};", ["acc += {n};"]),
    "enum2": ("enum En{u} { R{u} = 1, R{u}b } {n} = R{u}b;", ["acc += {n};"]),
    "tag": ("struct T{u} { int q; } {n} = { {i} };", ["acc += {n}.q;"]),
    "tagu": ("union T{u} { int q; char c; } {n} = { {i} };", ["acc += {n}.q;"]),
    "multi1": ("int {n}, *{n2}, {n3}[3];", []),
    "multi2": ("struct T{u} { int q; } {n} = { {i} }, *{n2} = &{n};", ["acc += {n}.q;", "acc += {n2}->q;"]),
    "multi3": ("int {n} = {i}, {n2} = {i};", ["acc += {n};", "{n2} = {n2} + 1;"]),
    "reg": ("register int {n} = {i};", ["acc += {n};", "{n}++;"]),
    "ext": ("extern int {n}_x;", []),
}

# kinds allowed where a plain scalar/pointer is required by a loop condition use
SCALARS = ("int", "char", "long", "uint", "short", "vol", "reg")
FUNC_LEVEL = ("int", "char", "long", "ptr", "arr", "arr0", "vol", "cnst", "flt", "st", "reg", "uint", "short",
              "vla", "carr", "cptr", "fp", "rp", "pv", "pvol", "vst", "anon", "tag", "enum1", "stat")
BLOCK_KINDS = list(KINDS.keys())

WEIGHTS = {"int": 6, "ptr": 4, "arr": 3, "vla": 3, "vol": 2, "cnst": 3, "flt": 2, "st": 3, "stat": 2, "fp": 2,
           "rp": 2, "pv": 2, "pvol": 1, "vst": 1, "anon": 2, "anonu": 1, "enum1": 2, "enum2": 1, "tag": 2,
           "tagu": 1, "multi1": 1, "multi2": 1, "multi3": 1, "reg": 1, "char": 2, "long": 2, "uint": 1, "short": 1, "cptr": 1, "arr0": 1,
           "carr": 1, "un": 1, "stp": 1, "stata": 1, "stats": 1, "statp": 1, "ext": 1}


class Gen:
    def __init__(self, rnd, mode):
        self.r = rnd
        self.mode = mode
        self.u = 0
        self.loops = 0
        self.counters = []
        self.scopes = [{}]
        self.depth = 0
        self.labels_pending = []
        self.allow_vla = True
        self.allow_goto = True
        self.names = POOL
        self.nloop = 0
        self.in_switch = 0
        self.deadmode = mode == "dead"
        self.inl = mode == "inl"
        self.nstmts = 0
        self.maxd = 3

    def nm(self):
        n = self.r.choice(self.names)
        return n

    def uid(self):
        self.u += 1
        return self.u

    def kind_for(self, level0=False):
        ks = [k for k in (FUNC_LEVEL if level0 else BLOCK_KINDS) if WEIGHTS.get(k, 1) > 0]
        if not self.allow_vla:
            ks = [k for k in ks if k != "vla"]
        w = [WEIGHTS.get(k, 1) for k in ks]
        return self.r.choices(ks, w)[0]

    def visible(self, name):
        for s in reversed(self.scopes):
            if name in s:
                return s[name]
        return None

    def decl(self, name, kind):
        d, uses = KINDS[kind]
        if kind.startswith("multi") and "{n2}" in d:
            pass
        u = self.uid()
        text = d.replace("{n}", name).replace("{u}", str(u)).replace("{i}", str(self.r.randint(0, 9)))
        # `extern int a_x;` declares a_x, not `a`
        return text

    def usable(self, name):
        k = self.visible(name)
        if k is None:
            return []
        if k == "ext":
            return []
        if k == "stp2":
            return ["acc += %s->q;" % name]
        if k not in KINDS:
            return []
        d, uses = KINDS[k]
        return [u.replace("{n}", name) for u in uses]

    def use_stmt(self, pad):
        cands = []
        for n in self.names:
            for u in self.usable(n):
                cands.append(u)
        if not cands:
            return pad + "acc++;"
        return pad + self.r.choice(cands)

    def cond(self):
        # loop condition using the loop counter and maybe a visible scalar
        return None

    def new_counter(self):
        self.nloop += 1
        c = "L%d" % self.nloop
        self.counters.append(c)
        return c

    def declare_stmt(self, pad, level0=False):
        scope = self.scopes[-1]
        n = self.nm()
        tries = 0
        while n in scope and tries < 8:
            n = self.nm()
            tries += 1
        if n in scope:
            return pad + self.use_stmt("")
        k = self.kind_for(level0)
        out = []
        n2 = n3 = None
        if k.startswith("multi"):
            free = [x for x in self.names if x not in scope and x != n]
            if len(free) < 2:
                k = "int"
            else:
                self.r.shuffle(free)
                n2, n3 = free[0], free[1]
        # sometimes a typedef / static_assert next to the declaration
        if not level0 and self.r.random() < 0.08:
            u = self.uid()
            out.append(pad + "typedef int TD%d;" % u)
        if not level0 and self.r.random() < 0.06:
            out.append(pad + '_Static_assert(1, "sa");')
        if k == "ext":
            out.append(pad + "extern int %s;" % n)  # refers to a global named like the pool name
            scope[n] = "ext"
            return "\n".join(out)
        text = self.decl(n, k)
        if n2 is not None:
            text = text.replace("{n2}", n2).replace("{n3}", n3)
        scope[n] = k
        if k == "multi1":
            scope[n] = "int"; scope[n2] = "ptr"; scope[n3] = "arr0"
        elif k == "multi2":
            scope[n] = "tag"; scope[n2] = "stp2"
        elif k == "multi3":
            scope[n] = "int"; scope[n2] = "int"
        out.append(pad + text)
        # an initialising use sometimes
        return "\n".join(out)

    def loop_stmt(self, pad, depth):
        kind = self.r.choice(["while", "dowhile", "for", "forc", "forinit", "forinitc", "while", "for"])
        pad2 = pad + "    "
        c = self.new_counter()
        n = self.r.choice(["n", "n + 1", "g[1]", "acc & 3"])
        out = []
        self.loops += 1
        body_scope = {}
        if kind == "while":
            out.append(pad + "%s = 0;" % c)
            out.append(pad + "while (%s < %s) {" % (c, n))
            out.append(pad2 + "%s++;" % c)
            out.append(self.block_body(pad2, depth + 1, {}))
            out.append(pad + "}")
        elif kind == "dowhile":
            out.append(pad + "%s = 0;" % c)
            out.append(pad + "do {")
            out.append(pad2 + "%s++;" % c)
            out.append(self.block_body(pad2, depth + 1, {}))
            out.append(pad + "} while (%s < %s);" % (c, n))
        elif kind == "for":
            out.append(pad + "for (%s = 0; %s < %s; %s++) {" % (c, c, n, c))
            out.append(self.block_body(pad2, depth + 1, {}))
            out.append(pad + "}")
        elif kind == "forc":
            out.append(pad + "for (%s = 0; %s < %d; %s++) {" % (c, c, self.r.randint(1, 3), c))
            out.append(self.block_body(pad2, depth + 1, {}))
            out.append(pad + "}")
        else:
            # for-init declaring a pool name (a hider) or a fresh one
            hn = self.nm() if self.r.random() < 0.8 else "k%d" % self.uid()
            hk = self.r.choice(["int", "int", "int", "ptr", "flt", "long", "cnst", "st", "arr", "vol", "stat", "anon", "enum1", "vla", "tag", "fp"])
            if hk in ("st", "arr", "anon", "tag", "fp", "vla", "stat", "enum1", "cnst", "vol", "flt"):
                # for-init: declare the hider as a separate-kind first declarator is not possible for all; use int counter
                # plus a second declarator only for supported shapes
                pass
            if kind == "forinit":
                lim = self.r.choice(["n", "g[1]", "acc & 3"])
                dk = hk
            else:
                lim = str(self.r.randint(1, 3))
                dk = "int"
            if dk in ("int", "long", "char", "uint", "short"):
                typ = {"int": "int", "long": "long", "char": "char", "uint": "unsigned", "short": "short"}[dk]
                head = "for (%s %s = 0; %s < %s; %s++)" % (typ, hn, hn, lim, hn)
                sc = {hn: dk}
            elif dk == "ptr":
                head = "for (int *%s = g; %s < g + %s; %s++)" % (hn, hn, lim if lim.isdigit() else "3", hn)
                sc = {hn: "ptr"}
            elif dk == "flt":
                head = "for (float %s = 0; %s < %s; %s += 1.0f)" % (hn, hn, lim, hn)
                sc = {hn: "flt"}
            elif dk == "long":
                head = "for (long %s = 0; %s < %s; %s++)" % (hn, hn, lim, hn)
                sc = {hn: "long"}
            else:
                # a hider of another kind next to the counter: `for (int k = 0, <name>...` is limited, use two declarators
                cn = "k%d" % self.uid()
                if dk == "st":
                    head = "for (int %s = 0; %s < %s; %s++)" % (cn, cn, lim, cn)
                    sc = {cn: "int"}
                else:
                    head = "for (int %s = 0; %s < %s; %s++)" % (cn, cn, lim, cn)
                    sc = {cn: "int"}
            out.append(pad + head + " {")
            out.append(self.block_body(pad2, depth + 1, {}, extra=sc))
            out.append(pad + "}")
        self.loops -= 1
        return "\n".join(out)

    def block_body(self, pad, depth, scope0, extra=None):
        # `extra` names are visible in this block but declared by an enclosing for-init (outer scope)
        if extra:
            self.scopes.append(dict(extra))
        self.scopes.append(dict(scope0))
        lines = []
        count = self.r.randint(1, 3)
        pending = []
        for _ in range(count):
            lines.append(self.stmt(pad, depth))
            if self.r.random() < 0.05 and self.allow_goto and self.labels_pending is not None and depth > 0:
                pass
        # pending labels declared at this level
        if os.environ.get("NOPRUNE"):
            for nme in list(self.scopes[-1]):
                if nme not in scope0 and nme in self.scopes[-1]:
                    lines.append(pad + "acc += (int)sizeof(%s);" % nme)
        self.scopes.pop()
        if extra:
            self.scopes.pop()
        return "\n".join(l for l in lines if l)

    def stmt(self, pad, depth):
        self.nstmts += 1
        r = self.r.random()
        maxd = self.maxd
        if depth >= maxd:
            r = self.r.choice([0.1, 0.3, 0.5])
        if r < 0.28:
            return self.declare_stmt(pad)
        if r < 0.40:
            return self.use_stmt(pad)
        if r < 0.62:
            return self.loop_stmt(pad, depth)
        if r < 0.74:
            # nested block
            pad2 = pad + "    "
            return pad + "{\n" + self.block_body(pad2, depth + 1, {}) + "\n" + pad + "}"
        if r < 0.82:
            pad2 = pad + "    "
            cond = self.r.choice(["n > 1", "acc > 3", "g[2] > 2"])
            s = pad + "if (%s) {\n" % cond + self.block_body(pad2, depth + 1, {}) + "\n" + pad + "}"
            if self.r.random() < 0.5:
                s += " else {\n" + self.block_body(pad2, depth + 1, {}) + "\n" + pad + "}"
            return s
        if r < 0.88 and self.in_switch == 0:
            pad2 = pad + "    "
            self.in_switch += 1
            s = pad + "switch (n & 3) {\n"
            s += pad + "case 0: {\n" + self.block_body(pad2, depth + 1, {}) + "\n" + pad2 + "break;\n" + pad + "}\n"
            s += pad + "case 1:\n" + pad2 + "acc++;\n"
            if self.r.random() < 0.5:
                s += pad + "case 2: {\n" + self.block_body(pad2, depth + 1, {}) + "\n" + pad + "}\n"
            s += pad + "default:\n" + pad2 + "acc--;\n" + pad + "}"
            self.in_switch -= 1
            return s
        if r < 0.92 and self.loops > 0:
            return pad + self.r.choice(["if (acc > 7) break;", "if (acc > 9) continue;", "if (n > 5) break;"])
        if r < 0.95 and self.allow_goto:
            lab = "Z%d" % self.uid()
            self.labels_pending.append(lab)
            return pad + "if (acc > 11) goto %s;" % lab
        return self.use_stmt(pad)

    def function(self, name, maxd=None):
        self.scopes = [{}]
        self.counters = []
        self.nloop = 0
        self.labels_pending = []
        self.loops = 0
        self.allow_goto = self.r.random() < 0.4
        self.allow_vla = not self.allow_goto and self.r.random() < 0.6
        if self.deadmode:
            self.allow_vla = False
        lines = []
        params = ["int n"]
        # outer objects with pool names: some params, some function-level locals
        outer = []
        ps = {}
        for nme in self.names:
            r = self.r.random()
            if r < 0.15:
                continue
            if r < 0.35:
                k = self.r.choice(["int", "ptr", "char"])
                if k == "int":
                    params.append("int %s" % nme)
                elif k == "ptr":
                    params.append("int *%s" % nme)
                else:
                    params.append("char %s" % nme)
                ps[nme] = k
                continue
            k = self.kind_for(True)
            if k == "vla":
                k = "arr"
            outer.append((nme, k))
        self.scopes[0] = dict(ps)
        for nme, k in outer:
            text = self.decl(nme, k).replace("NVLA", "n")
            self.scopes[0][nme] = k
            lines.append("    " + text)
        body = []
        nst = self.r.randint(2, 5)
        for _ in range(nst):
            body.append(self.stmt("    ", 0))
        # labels: place all pending labels at the function end (forward gotos out of anything are legal; keep the
        # labelled statement a null statement)
        tail = []
        for lab in self.labels_pending:
            tail.append("%s: ;" % lab)
        decl_counters = ["    int %s;" % c for c in self.counters]
        self.last_args = ", ".join("g" if "*" in p else "1" for p in params)
        src = "int %s(%s)\n{\n" % (name, ", ".join(params))
        src += "\n".join(decl_counters + lines + body)
        if self.deadmode and self.r.random() < 0.5:
            pass
        src += "\n" + "\n".join("    " + t for t in tail) + "\n    return acc;\n}\n"
        return src.replace("NVLA", "n")

    def program(self, nfuncs):
        out = [HDR]
        for e in ("a", "b", "c", "d", "e"):
            out.append("int %s_x;" % e)
        names = []
        for i in range(nfuncs):
            nm = "f%d" % i
            out.append(self.function(nm))
            names.append("%s(%s)" % (nm, self.last_args))
        call = " + ".join(names)
        out.append("int main(void) { return %s; }\n" % call)
        return "\n".join(out)


def longname(rnd, length):
    base = rnd.choice(["n", "q", "w"])
    return (base * (length - 2)) + "_" + rnd.choice("xyz")


def main():
    out = Path(sys.argv[1])
    n = int(sys.argv[2])
    seed = int(sys.argv[3])
    mode = sys.argv[4] if len(sys.argv) > 4 else "plain"
    out.mkdir(parents=True, exist_ok=True)
    for i in range(n):
        rnd = random.Random(seed * 1000003 + i)
        g = Gen(rnd, mode)
        if mode == "long":
            ln = rnd.randint(28, 63)
            g.names = [longname(rnd, ln)] + [longname(rnd, max(5, ln - rnd.randint(0, 3))) + "k" + str(j) for j in range(1)] + ["a"]
        src = g.program(rnd.randint(1, 3))
        if mode == "long":
            # the pool placeholders in the header use a_x etc.; keep them
            pass
        (out / ("g%d_%04d.c" % (seed, i))).write_text(src)


if __name__ == "__main__":
    main()
