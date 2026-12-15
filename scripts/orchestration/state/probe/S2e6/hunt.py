#!/usr/bin/env python3
"""S2e6 generated-program hunt: parent compiler vs the stamped compiler, struct/union locals.

usage: hunt.py N SEED [valid|directed|invalid]
Valid programs declare struct/union/volatile-struct/typedef'd-struct locals in nested blocks and for-inits
that hide parameters, globals, statics, enumerators, typedef names and each other, with tag shadowing,
anonymous structs, a struct defined in the declaration span, block typedefs, field-name collisions,
replayed initializer idents, goto spans and dead-code struct stores.  Every program is compiled with the
parent and the new compiler (audit on/off, four flag sets, a MIR-report subset); .MAC, stdout, stderr
(diagnostic text and line) and rc must agree, and no `#d<digit>` may appear in any new output.
The new compiler is also run once with DCC_BIND_STATS=1 to count stamped / withheld / skipped records.
"""
import os
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

NEW = os.environ.get("HUNT_NEW", "/home/dave/dcc-wt/s2e6/dcc")
OLD = os.environ.get("HUNT_OLD", "/home/dave/dcc-wt/s2e6/build/dcc-parent")
WORK = Path(os.environ.get("HUNT_WORK", "/home/dave/dcc-plan/probe/S2e6/hunt-work"))

PLAIN = ["a", "b", "s", "t", "u", "w", "k", "q2", "pp", "r2", "g1", "gs2", "cnt", "E2", "sink2"]
COLLIDE = ["x", "y", "m"]
GLOBALS = """\
enum { E1 = 3, E2 = 5 };
typedef int TI;
struct P { int x; int y; };
struct Q { struct P in; int arr[3]; int *p; };
union U { int i; char c[2]; };
struct B { unsigned a : 3; unsigned b : 5; int c; };
struct S { int m; };
struct FW;
struct FW *gfw;
struct FW { int q; int m; };
typedef struct P TP;
typedef volatile struct P VP;
int g1 = 4, ga[4] = { 1, 2, 3, 4 };
struct P gs = { 1, 2 };
struct P gar[2];
volatile struct P gvs;
int sink;
struct P mk(int a) { struct P r; r.x = a; r.y = a + 1; return r; }
int take(struct P p) { return p.x + p.y; }
"""


class Gen:
    def __init__(self, rnd):
        self.r = rnd
        self.collide = rnd.random() < 0.15
        self.scopes = []
        self.tmp = 0

    def visible(self):
        seen = {}
        for scope in self.scopes:
            for n, cls, w in scope:
                seen[n] = (n, cls, w)
        return list(seen.values())

    def of(self, classes):
        return [v for v in self.visible() if v[1] in classes]

    def pick_name(self, taken):
        pool = [n for n in PLAIN if n not in taken]
        if self.collide and self.r.random() < 0.12:
            pool = [n for n in COLLIDE if n not in taken] or pool
        return self.r.choice(pool)

    def term(self):
        r = self.r
        vis = self.visible()
        if r.random() < 0.15 or not vis:
            return str(r.randint(0, 9))
        n, cls, _ = r.choice(vis)
        if cls == "i":
            return n
        if cls in "sv":
            return "%s.%s" % (n, r.choice("xy"))
        if cls == "u":
            return "%s.%s" % (n, r.choice(["i", "c[0]", "c[1]"]))
        if cls == "q":
            return r.choice(["%s.in.x", "%s.arr[2]", "*%s.p"]) % n
        if cls == "b":
            return "%s.%s" % (n, r.choice("abc"))
        if cls == "o":
            return "%s.m" % n
        if cls == "p":
            return "%s->%s" % (n, r.choice("xy"))
        if cls == "a":
            return "%s[%d].%s" % (n, r.randint(0, 1), r.choice("xy"))
        return "1"

    def expr(self):
        r = self.r
        t = self.term()
        for _ in range(r.randint(0, 2)):
            t = "%s %s %s" % (t, r.choice("+-*&|^"), self.term())
        c = r.random()
        vis = self.visible()
        if c < 0.1 and vis:
            return "sizeof(%s)" % r.choice(vis)[0]
        if c < 0.15:
            return "sizeof(struct P) + %s" % t
        if c < 0.2:
            return "E1 + %s" % t
        return t

    def decl(self, taken):
        r = self.r
        n = self.pick_name(taken)
        kind = r.choice(["sp", "sp", "sp", "vs", "u", "q", "b", "init_copy", "init_br", "init_int", "tdt", "tdv",
                         "cv", "static_s", "arr", "ptr", "o_tag", "o_anon", "o_span", "tdblock", "int", "int",
                         "static_i", "fw", "sp"])
        self.scopes[-1].append((n, "x", False))
        init = self.expr()
        self.scopes[-1].pop()
        pre = []
        if kind == "sp":
            return n, "s", ["struct P %s;" % n, "%s.x = %s; %s.y = %d;" % (n, init, n, r.randint(0, 9))]
        if kind == "vs":
            return n, "v", ["volatile struct P %s;" % n, "%s.x = %s; %s.y = %d;" % (n, init, n, r.randint(0, 9))]
        if kind == "cv":
            return n, "v", ["const volatile struct P %s = { 1, 2 };" % n]
        if kind == "u":
            return n, "u", ["union U %s;" % n, "%s.i = %s;" % (n, init)]
        if kind == "q":
            return n, "q", ["struct Q %s;" % n, "%s.in.x = 1; %s.arr[2] = 5; %s.p = &sink;" % (n, n, n)]
        if kind == "b":
            return n, "b", ["struct B %s;" % n, "%s.a = 5; %s.b = 17; %s.c = %s;" % (n, n, n, init)]
        if kind == "init_br":
            return n, "s", ["struct P %s = { %s, %d };" % (n, init, r.randint(0, 9))]
        if kind == "init_copy":
            src = [v for v in self.of("s")]
            if src:
                return n, "s", ["struct P %s = %s;" % (n, r.choice(src)[0])]
            return n, "s", ["struct P %s = gs;" % n]
        if kind == "init_int":
            src = self.of("s")
            base = r.choice(src)[0] if src else "gs"
            return n, "s", ["struct P %s;" % n, "{ int y2 = %s.x; int z[2]; z[0] = %s.x; z[1] = %s.y; "
                            "sink += y2 + z[1] + sizeof %s; }" % (base, base, base, base),
                            "%s.x = 1; %s.y = 2;" % (n, n)]
        if kind == "tdt":
            return n, "s", ["TP %s;" % n, "%s.x = %s; %s.y = 3;" % (n, init, n)]
        if kind == "tdv":
            return n, "v", ["VP %s;" % n, "%s.x = %s;" % (n, init)]
        if kind == "static_s":
            return n, "s", ["static struct P %s;" % n, "%s.x = %s;" % (n, init)]
        if kind == "arr":
            return n, "a", ["struct P %s[2];" % n, "%s[0].x = 1; %s[1].y = 2;" % (n, n)]
        if kind == "ptr":
            return n, "p", ["struct P *%s = &gs;" % n, "%s->x = %s;" % (n, init)]
        if kind == "o_tag":
            return n, "o", ["struct S { int m; int w; } %s;" % n, "%s.m = %s;" % (n, init)]
        if kind == "o_anon":
            return n, "o", ["struct { int m; int w; } %s;" % n, "%s.m = %s;" % (n, init)]
        if kind == "o_span":
            return n, "o", ["struct S %s;" % n, "%s.m = %s;" % (n, init)]
        if kind == "tdblock":
            tn = "BT%d" % r.randint(0, 2)
            return n, "s", ["typedef struct P %s;" % tn, "%s %s;" % (tn, n), "%s.x = %s; %s.y = 1;" % (n, init, n)]
        if kind == "fw":
            return n, "o", ["struct FW %s;" % n, "%s.m = %s;" % (n, init)]
        if kind == "static_i":
            return n, "i", ["static int %s;" % n, "%s = %d;" % (n, r.randint(0, 9))]
        return n, "i", ["int %s = %s;" % (n, init)]

    def block(self, depth, ind, in_loop):
        r = self.r
        self.scopes.append([])
        out = ["%s{" % ind]
        for _ in range(r.randint(1, 3)):
            taken = {n for n, _, _ in self.scopes[-1]}
            n, cls, lines = self.decl(taken)
            for l in lines:
                out.append("%s    %s" % (ind, l))
            self.scopes[-1].append((n, cls, True))
        for _ in range(r.randint(1, 4)):
            out.extend(self.stmt(depth, ind + "    ", in_loop))
        out.append("%s}" % ind)
        self.scopes.pop()
        return out

    def assign(self, ind):
        r = self.r
        c = r.random()
        structs = self.of("sv")
        if c < 0.2 and len(structs) >= 2:
            a = r.choice(structs)[0]
            b = r.choice(structs)[0]
            return ["%s%s = %s;" % (ind, a, b)]
        if c < 0.3 and structs:
            n = r.choice(structs)[0]
            return ["%s{ struct P *tp = &gs; tp = (struct P *)&%s; sink += tp->x; }" % (ind, n)]
        if c < 0.4 and structs:
            return ["%ssink += take(%s);" % (ind, r.choice([s for s in self.of("s")] or structs)[0])
                    ] if self.of("s") else ["%ssink += 1;" % ind]
        if c < 0.5 and self.of("s"):
            return ["%s%s = mk(%s);" % (ind, r.choice(self.of("s"))[0], self.expr())]
        w = self.of("i")
        if w and c < 0.7:
            n = r.choice(w)[0]
            return ["%s%s %s %s;" % (ind, n, r.choice(["=", "+=", "-=", "^="]), self.expr())]
        ps = self.of("p")
        if ps and c < 0.8:
            return ["%s%s->x += %s;" % (ind, r.choice(ps)[0], self.expr())]
        return ["%ssink += %s;" % (ind, self.expr())]

    def stmt(self, depth, ind, in_loop):
        r = self.r
        c = r.random()
        if depth > 0 and c < 0.2:
            return self.block(depth - 1, ind, in_loop)
        if depth > 0 and c < 0.32:
            kind = r.choice(["s", "s", "v", "i", "u"])
            taken = {nm for nm, _, _ in self.scopes[-1]}
            if kind != "i":
                taken |= {nm for nm, cl, _ in self.visible() if cl != "i"}
            n = self.pick_name(taken)
            self.scopes.append([])
            if kind == "s":
                head, ent, cond, step = "struct P %s = { 0, 1 }" % n, (n, "s", True), "%s.x < %d" % (n, r.randint(2, 4)), \
                                        r.choice(["%s.x++", "%s.x += 2", "++%s.x"]) % n
            elif kind == "v":
                head, ent, cond, step = "volatile struct P %s = { 0, 1 }" % n, (n, "v", True), "%s.x < 3" % n, "%s.x++" % n
            elif kind == "u":
                head, ent, cond, step = "union U %s" % n, (n, "u", True), "%s.i < 3" % n, "%s.i++" % n
                head = "union U %s = { 0 }" % n
            else:
                head, ent, cond, step = "int %s = 0" % n, (n, "i", True), "%s < 3" % n, "%s++" % n
            self.scopes[-1].append(ent)
            body = self.block(depth - 1, ind + "    ", True) if r.random() < 0.7 else \
                ["%s    %s" % (ind, l.strip()) for l in self.assign("")]
            self.scopes.pop()
            return ["%sfor (%s; %s; %s)" % (ind, head, cond, step)] + body
        if depth > 0 and c < 0.4:
            return ["%sif (%s) {" % (ind, self.expr())] + \
                   [l for _ in range(2) for l in self.stmt(depth - 1, ind + "    ", in_loop)] + ["%s}" % ind]
        if depth > 0 and c < 0.47:
            return (["%sswitch (%s & 3) {" % (ind, self.expr()), "%scase 0:" % ind] +
                    self.block(depth - 1, ind + "    ", in_loop) +
                    ["%s    break;" % ind, "%scase 1:" % ind] + self.assign(ind + "    ") +
                    ["%sdefault:" % ind] + self.block(depth - 1, ind + "    ", in_loop) + ["%s}" % ind])
        if in_loop and c < 0.52:
            return ["%sif (%s) %s;" % (ind, self.expr(), r.choice(["break", "continue"]))]
        if c < 0.57 and depth > 0:
            self.tmp += 1
            lab = "L%d" % self.tmp
            return (["%sif (sink > %d) goto %s;" % (ind, r.randint(1, 9), lab)] +
                    self.block(depth - 1, ind, in_loop) + ["%s%s: sink++;" % (ind, lab)])
        if c < 0.62 and depth > 0:
            self.tmp += 1
            lab = "B%d" % self.tmp
            return (["%s%s: sink++;" % (ind, lab)] + self.block(depth - 1, ind, in_loop) +
                    ["%sif (sink < %d) goto %s;" % (ind, r.randint(1, 5), lab)])
        if c < 0.7:
            dead = r.choice([
                ["if (0) { struct P d1, d2; d2.x = 1; d1 = d2; sink = d1.x; }"],
                ["if (0) { struct P d1; d1.x = 1; sink = d1.y; }"],
                ["0 ? sink++ : sink--;"],
                ["if (0) { volatile struct P d1; d1.x = 1; sink = d1.y; }"],
                ["while (0) { union U d1; d1.i = 1; sink = d1.i; }"],
                ["for (;0;) { struct P d1; struct P *dp = &d1; dp->x = 2; }"],
            ])
            return ["%s%s" % (ind, l) for l in dead]
        if c < 0.75:
            v = self.visible()
            return ["%ssink += sizeof(%s) + sizeof(struct P);" % (ind, r.choice(v)[0] if v else "g1")]
        return self.assign(ind)

    def function(self, idx):
        r = self.r
        params = r.sample(["p", "v", "s", "k", "t"], r.randint(0, 3))
        ptypes = []
        scope = []
        for pn in params:
            if pn in "st" and r.random() < 0.5:
                ptypes.append("struct P %s" % pn)
                scope.append((pn, "s", True))
            else:
                ptypes.append("int %s" % pn)
                scope.append((pn, "i", True))
        out = ["int fn%d(%s)" % (idx, ", ".join(ptypes) or "void"), "{"]
        self.scopes = [scope, [("g1", "i", True), ("gs", "s", True)], []]
        taken = set(params) | {"g1", "gs"}
        out.append("    int r = 0;")
        self.scopes[-1].append(("r", "i", True))
        if r.random() < 0.5:
            n = self.pick_name(taken | {"r"})
            out.append("    static int %s;" % n)
            out.append("    %s = 6;" % n)
            self.scopes[-1].append((n, "i", True))
        if r.random() < 0.3:
            n = self.pick_name(taken | {"r"} | {n for n, _, _ in self.scopes[-1]})
            out.append("    struct P %s; %s.x = 1; %s.y = 2;" % (n, n, n))
            self.scopes[-1].append((n, "s", True))
        for _ in range(r.randint(2, 5)):
            out.extend(self.stmt(3, "    ", False))
        out.append("    return r + sink;")
        out.append("}")
        return "\n".join(out), ptypes

    def program(self):
        funcs = [self.function(i) for i in range(self.r.randint(1, 3))]
        calls = ""
        for i, (_, ptypes) in enumerate(funcs):
            args = ", ".join("gs" if t.startswith("struct") else "1" for t in ptypes)
            calls += " + fn%d(%s)" % (i, args)
        tail = ""
        if self.r.random() < 0.4:
            tail = "struct P late = { 3, 4 };\nstatic int after_g = 5;\n"
        return GLOBALS + "\n".join(f for f, _ in funcs) + "\n" + tail + \
            "int main(int argc, char **argv) { return argc%s; }\n" % calls


DIRECTED = [
    GLOBALS + """\
int f(int x, struct P s)
{
    int r = 0;
    { struct P x; x.x = 1; x.y = 2; r += x.x + x.y; }
    { struct P p; struct P *pp = &p; p.x = 1; p.y = 2; r += pp->x + x; }
    { struct Q s; s.in.x = 1; r += s.in.x; }
    return r + x + s.x;
}
int main(int argc, char **argv) { struct P a; a.x = 1; a.y = 2; return f(argc, a); }
""",
    GLOBALS + """\
int f(int n)
{
    int r = 0;
    { struct S { int m; } a; a.m = 1; { struct S { int m; int w; } a; a.m = 2; a.w = 3; r += a.m + a.w; } r += a.m; }
    { struct { int m; int w; } z; z.m = 1; z.w = 2; r += z.m + z.w; }
    { struct S2 { int a; int b; } t; t.a = n; t.b = 1; r += t.a + t.b; }
    { typedef struct P BP; BP p; p.x = 1; p.y = 2; r += p.x + p.y; }
    { struct FW f; f.q = 1; r += f.q; }
    return r;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int n)
{
    int r = 0;
    switch (n) {
    case 0: { struct P t; t.x = 1; r += t.x; goto done; }
    case 1: { volatile struct P t; t.x = 2; if (n) goto done; r += t.x; }
    case 2: { union U t; t.i = 3; r += t.i; break; }
    default: { struct P t; t.x = 4; for (;;) { t.x--; if (t.x < 0) break; if (t.x == 2) continue; r += t.x; } }
    }
    { struct P u; u.x = 1;
again:
      u.x++; r += u.x; if (u.x < 4) goto again; }
done:
    { struct P u; u.x = 5; r += u.x; }
    return r;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int argc)
{
    int r = 0;
    if (0) { struct P s, t; s.x = 1; t = s; r = t.x; }
    r += argc ? 1 : 2;
    0 ? (r += 1) : (r += 2);
    { struct P s; s.x = 1; if (0) { s = gs; } r += s.x; }
    return r;
}
int main(int argc, char **argv) { return f(argc); }
""",
]
INVALID = [
    "struct P { int x; };\nint main(void) { struct P a; int a; a.x = 1; return 0; }\n",
    "struct P { int x; };\nint main(void) { int a = 1; struct P a; a.x = 1; return a.x; }\n",
    "struct P { int x; };\nint main(void) { static int a = 1; struct P a; return a.x; }\n",
    "struct P { int x; };\nint main(void) { volatile struct P a; struct P a; return 0; }\n",
    "struct P { int x; };\nint main(void) { struct P a; volatile struct P a; return 0; }\n",
    "struct P { int x; };\nint main(void) { struct P a; static struct P a; return a.x; }\n",
    "struct P { int x; };\nint main(void) { { struct P v; v.x = 1; } return v.x; }\n",
    "struct P { int x; };\nint f(struct P a) { struct P a; return a.x; }\nint main(void) { return 0; }\n",
    "struct P { int x; };\nint main(void) { struct P a; return a.z; }\n",
    "struct P { int x; };\nint main(void) { struct P a; return a->x; }\n",
    "struct P { int x; };\nint main(void) { struct P *a; return a.x; }\n",
    "struct P { int x; };\nint main(void) { struct Z a; return 0; }\n",
    "struct P { int x; };\nstruct Q { int y; };\nint main(void) { struct P a; struct Q b; a = b; return 0; }\n",
    "struct P { int x; };\nint main(void) { for (struct P a = { 1 }; a.x < 2; a.x++) { int a = 2; struct P a; } return 0; }\n",
    "struct P { int x; };\nint main(void) { goto l; { struct P v; v.x = 1; l: return v.x; } }\n",
    "struct P { int x; };\nint main(void) { struct P a; struct P a; return 0; }\n",
    "union U { int i; };\nint main(void) { union U a; int a; return 0; }\n",
    "struct P { int x; };\nint main(void) { struct P a, a; return 0; }\n",
    "struct P { int x; };\nint main(void) { { struct P x; int x; return x.x; } }\n",
    "struct P { int x; };\nint main(void) { int x = 1; { struct P x; x.x = 2; int x = 3; return x; } }\n",
]


def run(compiler, wd, flags, env_extra):
    env = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT")}
    env.update(env_extra)
    out = wd / "t.mac"
    if out.exists():
        out.unlink()
    try:
        p = subprocess.run([compiler, str(wd / "t.c"), "-o", str(out)] + flags, env=env, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
    except subprocess.TimeoutExpired:
        return 124, "", "TIMEOUT", None
    mac = out.read_text(errors="replace").replace(str(wd), "W").split("\n", 1)[-1] if out.exists() else None
    return p.returncode, p.stdout.replace(str(wd), "W"), p.stderr.replace(str(wd), "W"), mac


STAT_KEYS = ("S2e6.id_insns_struct", "S2e6.id_insns_vstruct", "S2e6.id_decls_struct", "S2e6.id_decls_vstruct",
             "S2e6.guard_visible.struct", "S2e6.guard_visible.vstruct", "M1.rewrite.struct",
             "M1.rewrite.volatile.struct", "S2c1.bind_skipped_span", "S2c1.disagree", "S2c2.id_insns",
             "S2c2.id_m1_agree")


def stats(wd):
    env = {"DCC_BIND_AUDIT": "1", "DCC_BIND_STATS": "1"}
    e = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT")}
    e.update(env)
    p = subprocess.run([NEW, str(wd / "t.c"), "-o", str(wd / "s.mac")], env=e, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
    tot = {}
    for key in STAT_KEYS:
        tot[key] = sum(int(v) for v in re.findall(r"(?<![\w.])" + re.escape(key) + r"=(\d+)", p.stderr))
    return tot


def check(idx, src, report):
    with tempfile.TemporaryDirectory(dir=str(WORK)) as w:
        wd = Path(w)
        (wd / "t.c").write_text(src)
        diffs = []
        leaks = 0
        flagsets = [[], ["-g"], ["-gline"], ["-fno-narrow"]]
        old = None
        for flags in flagsets:
            old = run(OLD, wd, flags, {})
            for env in ({}, {"DCC_BIND_AUDIT": "1"}):
                new = run(NEW, wd, flags, env)
                if new != old:
                    diffs.append((flags, env, old, new))
                if any(isinstance(x, str) and re.search(r"#d[0-9]", x) for x in new):
                    leaks += 1
        if report:
            o2 = run(OLD, wd, [], {"DCC_MIR_REPORT": "1"})
            n2 = run(NEW, wd, [], {"DCC_MIR_REPORT": "1", "DCC_BIND_AUDIT": "1"})
            if n2 != o2:
                diffs.append((["report"], {}, o2, n2))
            if any(isinstance(x, str) and re.search(r"#d[0-9]", x) for x in n2):
                leaks += 1
        cl = subprocess.run(["clang", "-fsyntax-only", "-w", str(wd / "t.c")], stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL).returncode
        st = stats(wd) if old[0] == 0 else {}
        return idx, diffs, leaks, (old[0], cl), st


def main():
    n = int(sys.argv[1])
    seed = int(sys.argv[2])
    mode = sys.argv[3] if len(sys.argv) > 3 else "valid"
    WORK.mkdir(parents=True, exist_ok=True)
    if mode == "invalid":
        srcs = list(INVALID)
    elif mode == "directed":
        srcs = list(DIRECTED)
    else:
        srcs = [Gen(random.Random(seed * 100003 + i)).program() for i in range(n)]
    bad = 0
    leaks = 0
    rcs = {}
    totals = {}
    withstamp = 0
    with ThreadPoolExecutor(max_workers=8) as ex:
        futs = [ex.submit(check, i, s, i % 4 == 0) for i, s in enumerate(srcs)]
        for f in futs:
            idx, diffs, lk, rc, st = f.result()
            rcs[rc] = rcs.get(rc, 0) + 1
            leaks += lk
            for k, v in st.items():
                totals[k] = totals.get(k, 0) + v
            if st.get("S2e6.id_insns_struct", 0) + st.get("S2e6.id_insns_vstruct", 0) > 0:
                withstamp += 1
            if diffs:
                bad += 1
                path = WORK.parent / ("hunt-diff-%s-%d-%d.c" % (mode, seed, idx))
                path.write_text(srcs[idx])
                fl, env, old, new = diffs[0]
                print("DIFF", mode, seed, idx, fl, env, "rc", old[0], new[0], "mac-equal", old[3] == new[3],
                      "out-equal", old[1] == new[1], "err-equal", old[2] == new[2], "->", path)
            if lk:
                print("LEAK", mode, seed, idx)
    print("programs", len(srcs), "diffs", bad, "leaks", leaks, "programs-with-stamps", withstamp,
          "histogram (dcc rc, clang rc)", rcs)
    print("totals", totals)


main()
