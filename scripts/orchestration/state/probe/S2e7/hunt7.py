#!/usr/bin/env python3
"""S2e7 generated-program hunt: parent compiler vs the stamped compiler, block-scope static locals.

usage: hunt7.py N SEED [valid|directed|invalid|long]
Valid programs declare function-scope statics of every family (int/char/long/float/enum/pointer/array/
multi-dim array/string/struct/union/volatile/const/function pointer/row pointer/typedef'd), mixed declarators,
initializers that name earlier statics, statics hiding parameters/globals/enumerators/typedefs/outer locals and
being hidden by locals and for-inits, siblings with one spelling, switch bodies, goto spans, loops, static-address
initializers, 130-static blocks, long names.  Each program is compiled with the parent and the new compiler (audit
on/off, four flag sets, a MIR-report subset); .MAC (line 1 included, modulo the work path), stdout, stderr and rc must
agree, and no `#d<digit>` may appear in any new output.  The new compiler is also run with DCC_BIND_STATS=1 and
DCC_BIND_AUDIT=1 to total the S2e7 counters.
"""
import os
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

NEW = os.environ.get("HUNT_NEW", "/home/dave/dcc-wt/s2e7/dcc")
OLD = os.environ.get("HUNT_OLD", "/home/dave/dcc-wt/s2e7-base/dcc")
WORK = Path(os.environ.get("HUNT_WORK", "/home/dave/dcc-plan/probe/S2e7/hunt-work"))

PLAIN = ["a", "b", "s", "t", "u", "w", "k", "q2", "pp", "r2", "g1", "gs2", "cnt", "E2", "sink2", "x", "m"]
GLOBALS = """\
enum { E1 = 3, E2 = 5 };
enum E3 { EA, EB };
typedef int TI;
struct P { int x; int y; };
union U { int i; char c[2]; };
int g1 = 4, ga[4] = { 1, 2, 3, 4 };
struct P gs = { 1, 2 };
int sink;
int fnx(int v) { return v + 1; }
int fny(int v) { return v - 1; }
"""

INTERESTING = ["a", "b", "x", "g1", "E2", "s", "k"]


class Gen:
    def __init__(self, rnd, longnames=False):
        self.r = rnd
        self.longnames = longnames
        self.scopes = []
        self.tmp = 0
        self.uniq = 0
        self.exclude = set()
        self.mode = "mixed"

    def visible(self):
        seen = {}
        for scope in self.scopes:
            for n, cls in scope:
                seen[n] = (n, cls)
        return [v for v in seen.values() if v[0] not in self.exclude]

    def of(self, classes):
        return [v for v in self.visible() if v[1] in classes]

    def pick_name(self, taken):
        r = self.r
        if self.longnames and r.random() < 0.5:
            ln = r.choice([30, 40, 45, 46, 47, 48, 49, 50, 51, 52, 55, 58, 59, 60, 61, 62])
            base = r.choice(["n", "m", "q"])
            name = (base + "_" + "z" * ln)[:ln]
            if name not in taken:
                return name
        pool = [n for n in PLAIN if n not in taken]
        return r.choice(pool)

    def term(self):
        r = self.r
        vis = self.visible()
        if r.random() < 0.15 or not vis:
            return str(r.randint(0, 9))
        n, cls = r.choice(vis)
        if cls in "ikz":
            return n
        if cls == "f":
            return "(int)%s" % n
        if cls == "s":
            return "%s.%s" % (n, r.choice("xy"))
        if cls == "u":
            return "%s.%s" % (n, r.choice(["i", "c[0]", "c[1]"]))
        if cls == "a":
            return "%s[%d]" % (n, r.randint(0, 2))
        if cls == "m":
            return "%s[%d][%d]" % (n, r.randint(0, 1), r.randint(0, 1))
        if cls == "p":
            return "*%s" % n
        if cls == "g":
            return "%s(%d)" % (n, r.randint(0, 3))
        if cls == "r":
            return "%s[%d][%d]" % (n, r.randint(0, 1), r.randint(0, 2))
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
            return "E1 + %s" % t
        return t

    def decl(self, taken):
        r = self.r
        n = self.pick_name(taken)
        self.exclude = {n, n + "b", "mixb"}
        kind = r.choice(["si", "si", "si", "si0", "sc", "sl", "sf", "sp", "sa", "sa2", "ss", "su", "sv", "svs", "sk",
                         "sfp", "smix", "smix2", "sai", "sstr", "saddr", "ssz", "sen", "stype", "i", "ia",
                         "si", "sx", "sys"])
        # BUG-195: a static with an initializer ahead of a nested static aggregate is rejected by the
        # parent, so most functions keep the two apart; one in ten mixes them on purpose.
        agg_kinds = ("sa", "sa2", "ss", "su", "svs", "sai", "sstr")
        if self.mode == "agg" and kind not in ("si0", "sv", "smix2", "i", "ia") + agg_kinds[:5]:
            kind = r.choice(["si0", "sa", "sa2", "ss", "su", "sv", "svs", "smix2", "i", "ia"])
        if self.mode == "scalar" and kind in agg_kinds:
            kind = r.choice(["si", "sc", "sl", "sp", "sx"])
        visible_static_i = self.of("i")
        if kind == "si":
            return [(n, "i")], ["static int %s = %d;" % (n, r.randint(0, 9)), "%s += %s;" % (n, self.expr())]
        if kind == "si0":
            return [(n, "i")], ["static int %s;" % n, "%s = %s;" % (n, self.expr())]
        if kind == "sc":
            return [(n, "i")], ["static char %s = %d;" % (n, r.randint(0, 9)), "%s ^= %s;" % (n, self.expr())]
        if kind == "sl":
            return [(n, "i")], ["static long %s = %dL;" % (n, r.randint(0, 9)), "%s += %s;" % (n, self.expr())]
        if kind == "sf":
            return [(n, "f")], ["static float %s = 2;" % n, "%s += %s;" % (n, self.expr())]
        if kind == "sp":
            return [(n, "p")], ["static int *%s = &g1;" % n, "*%s += %s;" % (n, self.expr())]
        if kind == "sa":
            return [(n, "a")], ["static int %s[3];" % n, "%s[1] = %s;" % (n, self.expr())]
        if kind == "sai":
            return [(n, "a")], ["static int %s[3] = { 1, 2, 3 };" % n, "%s[2] += %s;" % (n, self.expr())]
        if kind == "sa2":
            return [(n, "m")], ["static int %s[2][2];" % n, "%s[1][0] = %s;" % (n, self.expr())]
        if kind == "sstr":
            return [(n, "a")], ["static char %s[] = \"hi\";" % n, "%s[0] ^= %s;" % (n, self.expr())]
        if kind == "ss":
            return [(n, "s")], ["static struct P %s;" % n, "%s.x = %s;" % (n, self.expr())]
        if kind == "su":
            return [(n, "u")], ["static union U %s;" % n, "%s.i = %s;" % (n, self.expr())]
        if kind == "sv":
            return [(n, "i")], ["static volatile int %s;" % n, "%s = %s;" % (n, self.expr())]
        if kind == "svs":
            return [(n, "s")], ["static volatile struct P %s;" % n, "%s.x = %s;" % (n, self.expr())]
        if kind == "sk":
            return [(n, "k")], ["static const int %s = %d;" % (n, r.randint(1, 9))]
        if kind == "sfp":
            return [(n, "g")], ["static int (*%s)(int) = %s;" % (n, r.choice(["fnx", "fny"])),
                                "sink += %s(1);" % n]
        if kind == "sprow":
            return [(n, "r")], ["static int (*%s)[3] = 0;" % n, "if (%s) sink += %s[0][1];" % (n, n)]
        if kind == "smix":
            m = n + "b" if len(n) < 55 else "mixb"
            return [(n, "i"), (m, "i")], ["static int %s = 1, %s = 2;" % (n, m), "%s += %s;" % (m, n)]
        if kind == "smix2":
            m = n + "b" if len(n) < 55 else "mixb"
            return [(n, "i"), (m, "i")], ["static int %s, %s;" % (n, m), "%s = %s; %s = %s;" % (n, self.expr(), m, n)]
        if kind == "saddr" and visible_static_i:
            src = r.choice(visible_static_i)[0]
            return [(n, "p")], ["static int *%s = &%s;" % (n, src), "*%s += 1;" % n]
        if kind == "ssz":
            vis = self.visible()
            src = r.choice(vis)[0] if vis else "g1"
            return [(n, "i")], ["static int %s = sizeof(%s);" % (n, src), "%s += 1;" % n]
        if kind == "sen":
            return [(n, "i")], ["static enum E3 %s = EB;" % n, "%s = %s;" % (n, self.expr())]
        if kind == "stype":
            return [(n, "i")], ["static TI %s = 2;" % n, "%s += %s;" % (n, self.expr())]
        if kind == "ia":
            return [(n, "a")], ["int %s[3];" % n, "%s[1] = %s;" % (n, self.expr())]
        if kind == "sx":
            return [(n, "i")], ["static int %s = 1;" % n, "{ int %s = %s; sink += %s; }" % (n, self.expr(), n)]
        if kind == "sys":
            return [(n, "i")], ["static short %s = 1;" % n, "%s += (short)(%s);" % (n, self.expr())]
        return [(n, "z")], ["int %s = %s;" % (n, self.expr())]

    def block(self, depth, ind, in_loop):
        r = self.r
        self.scopes.append([])
        out = ["%s{" % ind]
        for _ in range(r.randint(1, 3)):
            taken = {n for n, _ in self.scopes[-1]}
            ents, lines = self.decl(taken)
            self.exclude = set()
            for l in lines:
                out.append("%s    %s" % (ind, l))
            self.scopes[-1].extend(ents)
        for _ in range(r.randint(1, 4)):
            out.extend(self.stmt(depth, ind + "    ", in_loop))
        out.append("%s}" % ind)
        self.scopes.pop()
        return out

    def assign(self, ind):
        r = self.r
        c = r.random()
        w = self.of("iz")
        if w and c < 0.4:
            n = r.choice(w)[0]
            return ["%s%s %s %s;" % (ind, n, r.choice(["=", "+=", "-=", "^="]), self.expr())]
        a = self.of("a")
        if a and c < 0.55:
            return ["%s%s[%d] += %s;" % (ind, r.choice(a)[0], r.randint(0, 2), self.expr())]
        s = self.of("s")
        if s and c < 0.65:
            return ["%s%s.y = %s;" % (ind, r.choice(s)[0], self.expr())]
        p = self.of("p")
        if p and c < 0.75:
            return ["%s*%s += %s;" % (ind, r.choice(p)[0], self.expr())]
        i = self.of("iz")
        if i and c < 0.82:
            return ["%s{ int *ip = &%s; sink += *ip; }" % (ind, r.choice(i)[0])]
        if i and c < 0.88:
            return ["%s%s++;" % (ind, r.choice(i)[0])]
        return ["%ssink += %s;" % (ind, self.expr())]

    def stmt(self, depth, ind, in_loop):
        r = self.r
        c = r.random()
        if depth > 0 and c < 0.22:
            return self.block(depth - 1, ind, in_loop)
        if depth > 0 and c < 0.3:
            n = self.pick_name({nm for nm, _ in self.scopes[-1]})
            self.scopes.append([(n, "z")])
            body = self.block(depth - 1, ind + "    ", True) if r.random() < 0.7 else \
                ["%s    %s" % (ind, l.strip()) for l in self.assign("")]
            self.scopes.pop()
            return ["%sfor (int %s = 0; %s < %d; %s++)" % (ind, n, n, r.randint(2, 4), n)] + body
        if depth > 0 and c < 0.4:
            return ["%sif (%s) {" % (ind, self.expr())] + \
                   [l for _ in range(2) for l in self.stmt(depth - 1, ind + "    ", in_loop)] + ["%s}" % ind]
        if depth > 0 and c < 0.5:
            return (["%sswitch (%s & 3) {" % (ind, self.expr()), "%scase 0:" % ind] +
                    self.block(depth - 1, ind + "    ", in_loop) +
                    ["%s    break;" % ind, "%scase 1:" % ind] + self.assign(ind + "    ") +
                    ["%sdefault:" % ind] + self.block(depth - 1, ind + "    ", in_loop) + ["%s}" % ind])
        if in_loop and c < 0.55:
            return ["%sif (%s) %s;" % (ind, self.expr(), r.choice(["break", "continue"]))]
        if c < 0.6 and depth > 0:
            self.tmp += 1
            lab = "L%d" % self.tmp
            return (["%sif (sink > %d) goto %s;" % (ind, r.randint(1, 9), lab)] +
                    self.block(depth - 1, ind, in_loop) + ["%s%s: sink++;" % (ind, lab)])
        if c < 0.66 and depth > 0:
            self.tmp += 1
            lab = "B%d" % self.tmp
            return (["%s%s: sink++;" % (ind, lab)] + self.block(depth - 1, ind, in_loop) +
                    ["%sif (sink < %d) goto %s;" % (ind, r.randint(1, 5), lab)])
        if c < 0.72:
            dead = r.choice([
                ["if (0) { static int d1; d1 = 2; sink = d1; }"],
                ["0 ? sink++ : sink--;"],
                ["while (0) { static int d1; d1 = 1; sink = d1; }"],
                ["for (;0;) { static long d1; d1 = 2; }"],
            ])
            return ["%s%s" % (ind, l) for l in dead]
        if c < 0.77:
            v = self.visible()
            return ["%ssink += sizeof(%s) + sizeof(int);" % (ind, r.choice(v)[0] if v else "g1")]
        return self.assign(ind)

    def function(self, idx):
        r = self.r
        self.mode = r.choice(["agg", "agg", "agg", "scalar", "scalar", "scalar", "scalar", "mixed"])
        params = r.sample(["p", "v", "s", "k", "t"], r.randint(0, 3))
        scope = [(pn, "z") for pn in params]
        out = ["int fn%d(%s)" % (idx, ", ".join("int " + p for p in params) or "void"), "{"]
        self.scopes = [scope, [("g1", "i"), ("gs", "s")], []]
        out.append("    int r = 0;")
        self.scopes[-1].append(("r", "z"))
        if r.random() < 0.5:
            n = self.pick_name(set(params) | {"r", "g1", "gs"})
            out.append("    static int %s;" % n)
            out.append("    %s = 6;" % n)
            self.scopes[-1].append((n, "i"))
        for _ in range(r.randint(2, 5)):
            out.extend(self.stmt(3, "    ", False))
        out.append("    return r + sink;")
        out.append("}")
        return "\n".join(out), len(params)

    def program(self):
        funcs = [self.function(i) for i in range(self.r.randint(1, 3))]
        calls = ""
        for i, (_, np) in enumerate(funcs):
            calls += " + fn%d(%s)" % (i, ", ".join("1" for _ in range(np)))
        return GLOBALS + "\n".join(f for f, _ in funcs) + "\n" + \
            "int main(int argc, char **argv) { return argc%s; }\n" % calls


def big_block(rnd):
    n = rnd.choice([40, 129, 130, 131, 150])
    lines = ["int f(int k)", "{", "    int r = 0;", "    {"]
    for i in range(n):
        lines.append("        static int v%d = %d;" % (i, i))
    for i in range(n):
        lines.append("        r += v%d + k;" % i)
        if i % 7 == 0:
            lines.append("        v%d += r;" % i)
    lines += ["    }", "    return r;", "}", "int main(void) { return f(1) + f(2); }"]
    return "\n".join(lines) + "\n"


DIRECTED = [
    GLOBALS + """\
int f(int x, int s)
{
    int r = 0;
    { static int x = 1; x += 2; r += x; }
    { static int s; s += 3; r += s; { int s = 5; r += s; } r += s; }
    { static int g1 = 7; r += g1; }
    { static int E2 = 9; r += E2; }
    { static TI TI = 4; r += TI; }
    return r + x + s + g1 + E2;
}
int main(int argc, char **argv) { return f(argc, 2); }
""",
    GLOBALS + """\
int f(int n)
{
    int r = 0;
    switch (n) {
    case 0: { static int t = 1; r += t++; goto done; }
    case 1: { static int t = 2; if (n) goto done; r += t; }
    default: { static int t = 4; for (;;) { t--; if (t < 0) break; r += t; } }
    }
    { static int u = 1;
again:
      u++; r += u; if (u < 4) goto again; }
done:
    { static int u = 5; r += u; }
    return r;
}
int main(int argc, char **argv) { return f(argc) + f(0) + f(1); }
""",
    GLOBALS + """\
int f(int k)
{
    int r = 0;
    { static int a = 1, b = 2, c = 3; r += a + b + c; }
    { static int a, b; a = k; b = a; r += a + b; }
    { static int a = 2; static int b = 3; { static int a = 4; r += a + b; } r += a; }
    { static int arr[3] = { 1, 2, 3 }; { int arr = 5; r += arr; } r += arr[1]; }
    { static struct P p = { 1, 2 }; { struct P p; p.x = 3; r += p.x; } r += p.y; }
    { static int *q = &g1; { static int *q = &sink; *q += 1; } r += *q; }
    return r;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int k)
{
    int r = 0;
    { static int a = 1; for (int a = 0; a < 3; a++) r += a; r += a; }
    { static int a = 1; { static int a = 2; { static int a = 3; r += a; } r += a; } r += a; }
    { int a = 1; { static int a = 2; { int a = 3; r += a; } r += a; } r += a; }
    { static volatile int v = 1; v += k; r += v; }
    { static volatile struct P vs; vs.x = 1; r += vs.x; }
    { static const int c = 5; r += c; }
    { static int (*fp)(int) = fnx; r += fp(1); }
    { static float fl = 2.0f; fl += 1; r += (int)fl; }
    return r;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int k)
{
    static int top = 1;
    int r = top;
    { static int top2 = 2; top += top2; r += top; }
    { int top = 5; { static int top2 = 3; r += top + top2; } }
    { static int top = 7; r += top; }
    return r + top;
}
int g(int k)
{
    { static int top = 8; r_dummy: top++; if (top < 10) goto r_dummy; return top; }
}
int main(int argc, char **argv) { return f(argc) + g(argc) + f(0); }
""",
]
# Invalid or compile-rejected programs: the diagnostic and the .MAC must agree with the parent, except for the
# same-scope redeclarations that the parent accepts and mis-resolves.
INVALID = [
    "int main(void) { { static int (*rp)[3] = 0; if (rp) return rp[0][1]; return 0; } }\n",
    "int main(void) { { static int a = 1, b = a; return a + b; } }\n",
    "int main(void) { static int a = 1, b = a; return a + b; }\n",
    "int main(void) { { static int a = 1; static int b = a; return b; } }\n",
    "int main(void) { static int a = 1; int a = 2; return a; }\n",
    "int main(void) { int a = 2; static int a = 1; return a; }\n",
    "int main(void) { static int a = 1; static int a = 2; return a; }\n",
    "int main(void) { { static int a = 1; int a = 2; return a; } }\n",
    "int main(void) { { int a = 2; static int a = 1; return a; } }\n",
    "int main(void) { { static int a = 1; static int a = 2; return a; } }\n",
    "int main(void) { { static int a; extern int a; return a; } }\n",
    "int main(void) { { static int a; static char a; return a; } }\n",
    "int main(void) { { static int a, a; return a; } }\n",
    "int main(void) { { static int a[2]; int a; return a; } }\n",
    "int main(void) { { static int a; return b; } }\n",
    "int main(void) { { static int a; } return a; }\n",
    "int main(void) { for (static int i = 0; i < 2; i++) ; return 0; }\n",
    "int main(void) { { static int a = main(); return a; } }\n",
    "int g; int main(void) { { static int a = g; return a; } }\n",
    "int main(int k) { { static int a = k; return a; } }\n",
    "int main(void) { { static int a = 1; a(); return a; } }\n",
    "int main(void) { { static int a = 1; return a.x; } }\n",
    "int main(void) { { static int a = 1; return *a; } }\n",
    "int main(void) { goto l; { static int a = 1; l: return a; } }\n",
    "int main(void) { { static struct S { int m; } a; struct S { int m; int w; } b; return a.m + b.w; } }\n",
    "int main(void) { { static struct S a; return a.m; } }\n",
    "int main(void) { { static int a = (1,2); return a; } }\n",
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
    mac = out.read_text(errors="replace").replace(str(wd), "W") if out.exists() else None
    if mac is not None:
        lines = mac.split("\n", 1)
        mac = re.sub(r"built with .*", "built with V", lines[0]) + "\n" + (lines[1] if len(lines) > 1 else "")
    return p.returncode, p.stdout.replace(str(wd), "W"), p.stderr.replace(str(wd), "W"), mac


STAT_KEYS = ("S2e7.id_decls_static", "S2e7.id_insns_static", "S2e7.id_decls_static_agg", "S2e7.id_insns_static_agg",
             "S2e7.id_decls_static_vol", "S2e7.id_insns_static_vol", "S2e7.static_published", "S2e7.static_linked",
             "S2e7.static_unlinked", "S2e7.static_note_unpublished", "S2e7.static_link_name_mismatch",
             "S2e7.static_publish_skipped", "S2e7.static_name_long", "S2e7.guard_visible.static",
             "M1.rewrite.static", "S2c1.bind_skipped_span", "S2c1.disagree", "S2c2.id_insns", "S2c2.id_m1_agree")


def stats(wd):
    e = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT")}
    e.update({"DCC_BIND_AUDIT": "1", "DCC_BIND_STATS": "1"})
    p = subprocess.run([NEW, str(wd / "t.c"), "-o", str(wd / "s.mac")], env=e, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
    tot = {}
    for key in STAT_KEYS:
        tot[key] = sum(int(v) for v in re.findall(r"(?<![\w.])" + re.escape(key) + r"=(\d+)", p.stderr))
    gap = tot["S2e7.static_published"] - tot["S2e7.static_linked"] - tot["S2e7.static_unlinked"]
    tot["gap_published_minus_linked_unlinked.rc0"] = gap if p.returncode == 0 else 0
    tot["gap_published_minus_linked_unlinked.rc_fail"] = 0 if p.returncode == 0 else gap
    return tot


def check(idx, src, report):
    with tempfile.TemporaryDirectory(dir=str(WORK)) as w:
        wd = Path(w)
        (wd / "t.c").write_text(src)
        diffs = []
        leaks = 0
        old = None
        for flags in ([], ["-g"], ["-gline"], ["-fno-narrow"]):
            old = run(OLD, wd, flags, {}) if not flags else old
            if flags:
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
        st = stats(wd)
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
    elif mode == "long":
        srcs = [Gen(random.Random(seed * 100003 + i), True).program() for i in range(n)]
        srcs += [big_block(random.Random(seed + i)) for i in range(4)]
    else:
        srcs = [Gen(random.Random(seed * 100003 + i)).program() for i in range(n)]
        srcs += [big_block(random.Random(seed + i)) for i in range(2)]
    bad = 0
    leaks = 0
    rcs = {}
    totals = {}
    withstamp = 0
    with ThreadPoolExecutor(max_workers=int(os.environ.get("HUNT_JOBS", "8"))) as ex:
        futs = [ex.submit(check, i, s, i % 4 == 0) for i, s in enumerate(srcs)]
        for f in futs:
            idx, diffs, lk, rc, st = f.result()
            rcs[rc] = rcs.get(rc, 0) + 1
            leaks += lk
            for k, v in st.items():
                totals[k] = totals.get(k, 0) + v
            if st.get("S2e7.id_insns_static", 0) + st.get("S2e7.id_insns_static_agg", 0) + \
                    st.get("S2e7.id_insns_static_vol", 0) > 0:
                withstamp += 1
            if diffs:
                bad += 1
                path = WORK.parent / ("hunt7-diff-%s-%d-%d.c" % (mode, seed, idx))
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
