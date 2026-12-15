#!/usr/bin/env python3
"""S2e5 generated-program hunt: parent compiler vs the stamped compiler.

usage: hunt.py N SEED [invalid]
Valid programs mix volatile/const/float/int locals in nested blocks and for-inits that hide
parameters, globals, statics, enumerators, typedef names and each other.  Every program is
compiled with the parent and with the new compiler (audit on and off, several flag sets, a
MIR-report subset); .MAC, stderr (diagnostic text and line) and rc must agree.
"""
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

NEW = "/home/dave/dcc-wt/s2e5/dcc"
OLD = "/home/dave/dcc-wt/s2e5/build/dcc-parent"
WORK = Path("/home/dave/dcc-plan/probe/S2e5/hunt-work")

NAMES = ["a", "b", "v", "f", "c", "i", "p", "s", "k", "g1", "gf", "gv", "e1", "x", "y", "cnt"]
GLOBALS = """\
enum { E1 = 3, E2 = 5 };
typedef volatile int V;
typedef const int CI;
struct S { int v; float f; int c; int a; };
int g1 = 4, ga[4] = { 1, 2, 3, 4 };
float gf = 1.5f;
volatile int gv = 2;
const int gc = 7;
struct S gs = { 1, 2.0f, 3, 4 };
int sink;
"""


class Gen:
    def __init__(self, rnd, invalid):
        self.r = rnd
        self.invalid = invalid
        self.scopes = []
        self.tmp = 0

    # name table: (name, cls, writable); cls in i f p a
    def visible(self):
        seen = {}
        for scope in self.scopes:
            for n, cls, w in scope:
                seen[n] = (n, cls, w)
        return list(seen.values())

    def pick_name(self, taken):
        pool = [n for n in NAMES if n not in taken]
        return self.r.choice(pool)

    def term(self, want_float=False):
        r = self.r
        vis = self.visible()
        c = r.random()
        if c < 0.2 or not vis:
            return str(r.randint(0, 9))
        n, cls, w = r.choice(vis)
        if cls == "i":
            return n
        if cls == "f":
            return "(int)%s" % n
        if cls == "p":
            return "*%s" % n
        if cls == "a":
            return "%s[%d]" % (n, r.randint(0, 2))
        return "1"

    def expr(self):
        r = self.r
        t = self.term()
        for _ in range(r.randint(0, 2)):
            t = "%s %s %s" % (t, r.choice("+-*&|^"), self.term())
        c = r.random()
        if c < 0.08:
            return "sizeof(%s)" % self.r.choice([n for n, _, _ in self.visible()] or ["g1"])
        if c < 0.14:
            return "gs.v + gs.c"
        if c < 0.2:
            return "E1 + %s" % t
        return t

    def fexpr(self):
        vis = [v for v in self.visible() if v[1] == "f"]
        base = self.r.choice(vis)[0] if vis and self.r.random() < 0.7 else "1.5f"
        return "%s %s %s" % (base, self.r.choice("+-*/"), self.r.choice(["2.0f", "(float)%s" % self.term(), "2.5f"]))

    def decl(self, taken, for_init=False):
        r = self.r
        n = self.pick_name(taken)
        kind = r.choice(["vol", "vol", "const", "float", "float", "int", "ptrvol", "cv", "tdv", "tdc",
                         "uchar", "long", "static", "volptr", "arr", "ptr", "regi"])
        self.scopes[-1].append((n, "x", False))
        init = self.expr()
        fx = self.fexpr()
        self.scopes[-1].pop()
        if kind == "vol":
            return n, "i", True, "volatile int %s = %s;" % (n, init)
        if kind == "const":
            return n, "i", False, "const int %s = %d;" % (n, r.randint(0, 9))
        if kind == "float":
            return n, "f", True, "float %s = %s;" % (n, r.choice(["1.0f", "(float)(%s)" % init, fx]))
        if kind == "int":
            return n, "i", True, "int %s = %s;" % (n, init)
        if kind == "ptrvol":
            return n, "p", True, "int *volatile %s = &sink;" % n
        if kind == "volptr":
            return n, "p", True, "volatile int *%s = &gv;" % n
        if kind == "cv":
            return n, "i", False, "const volatile int %s = %d;" % (n, r.randint(0, 9))
        if kind == "tdv":
            return n, "i", True, "V %s = %s;" % (n, init)
        if kind == "tdc":
            return n, "i", False, "CI %s = %d;" % (n, r.randint(0, 9))
        if kind == "uchar":
            return n, "i", True, "volatile unsigned char %s = %s;" % (n, init)
        if kind == "long":
            return n, "i", True, "volatile long %s = %s;" % (n, init)
        if kind == "static":
            return n, "i", True, "static int %s = %d;" % (n, r.randint(0, 9))
        if kind == "arr":
            return n, "a", True, "int %s[3];" % n
        if kind == "ptr":
            return n, "p", True, "int *%s = &sink;" % n
        return n, "i", True, "register int %s = %s;" % (n, init)

    def block(self, depth, ind, in_loop):
        r = self.r
        self.scopes.append([])
        out = ["%s{" % ind]
        for _ in range(r.randint(1, 3)):
            taken = {n for n, _, _ in self.scopes[-1]}
            n, cls, w, text = self.decl(taken)
            out.append("%s    %s" % (ind, text))
            self.scopes[-1].append((n, cls, w))
            if cls == "a":
                out.append("%s    %s[0] = %s[1] = %s[2] = 1;" % (ind, n, n, n))
        for _ in range(r.randint(1, 4)):
            out.extend(self.stmt(depth, ind + "    ", in_loop))
        out.append("%s}" % ind)
        self.scopes.pop()
        return out

    def assign(self, ind):
        r = self.r
        w = [v for v in self.visible() if v[2] and v[1] in "ifp"]
        if not w:
            return ["%ssink += %s;" % (ind, self.expr())]
        n, cls, _ = r.choice(w)
        if cls == "f":
            return ["%s%s %s= %s;" % (ind, n, r.choice(["+", "-", "*", "/"]), self.fexpr()),
                    "%s%s%s;" % (ind, n, r.choice(["++", "--"]))] if r.random() < 0.3 else \
                   ["%s%s = %s;" % (ind, n, self.fexpr())]
        if cls == "p":
            return ["%ssink += *%s;" % (ind, n)]
        op = r.choice(["=", "+=", "-=", "*=", "^=", "|=", "<<=", "&="])
        if r.random() < 0.2:
            return ["%s%s%s;" % (ind, n, r.choice(["++", "--"]))]
        return ["%s%s %s %s;" % (ind, n, op, self.expr())]

    def stmt(self, depth, ind, in_loop):
        r = self.r
        c = r.random()
        if depth > 0 and c < 0.18:
            return self.block(depth - 1, ind, in_loop)
        if depth > 0 and c < 0.3:
            n = self.pick_name({n for n, _, _ in self.scopes[-1]})
            kind = r.choice(["vol", "vol", "int", "float", "const", "reg"])
            self.scopes.append([])
            if kind == "vol":
                head, ent = "volatile int %s = 0" % n, (n, "i", True)
            elif kind == "int":
                head, ent = "int %s = 0" % n, (n, "i", True)
            elif kind == "float":
                head, ent = "float %s = 0.0f" % n, (n, "f", True)
            elif kind == "const":
                head, ent = "const int %s = 3" % n, (n, "i", False)
            else:
                head, ent = "register int %s = 1" % n, (n, "i", True)
            self.scopes[-1].append(ent)
            if kind == "float":
                cond, step = "%s < 3.0f" % n, "%s += 1.0f" % n
            elif kind == "const":
                cond, step = "sink < %s * 9" % n, "sink += %s" % n
            else:
                cond, step = "%s < %d" % (n, r.randint(2, 5)), r.choice(["%s++" % n, "++%s" % n, "%s += 2" % n])
            body = self.block(depth - 1, ind + "    ", True) if r.random() < 0.7 else \
                   ["%s    %s" % (ind, l.strip()) for l in self.assign("")]
            self.scopes.pop()
            return ["%sfor (%s; %s; %s)" % (ind, head, cond, step)] + body
        if depth > 0 and c < 0.38:
            return ["%sif (%s) {" % (ind, self.expr())] + [l for _ in range(2) for l in self.stmt(depth - 1, ind + "    ", in_loop)] + ["%s}" % ind]
        if depth > 0 and c < 0.45:
            self.tmp += 1
            return (["%sswitch (%s & 3) {" % (ind, self.expr()), "%scase 0:" % ind] + self.block(depth - 1, ind + "    ", in_loop) +
                    ["%s    break;" % ind, "%scase 1:" % ind] + self.assign(ind + "    ") + ["%sdefault:" % ind] + self.block(depth - 1, ind + "    ", in_loop) + ["%s}" % ind])
        if in_loop and c < 0.5:
            return ["%sif (%s) %s;" % (ind, self.expr(), r.choice(["break", "continue"]))]
        if c < 0.55 and depth > 0:
            self.tmp += 1
            lab = "L%d" % self.tmp
            return ["%sif (sink > %d) goto %s;" % (ind, r.randint(1, 9), lab)] + self.block(depth - 1, ind, in_loop) + ["%s%s: sink++;" % (ind, lab)]
        if c < 0.6 and depth > 0:
            self.tmp += 1
            lab = "B%d" % self.tmp
            return ["%s%s: sink++;" % (ind, lab)] + self.block(depth - 1, ind, in_loop) + ["%sif (sink < %d) goto %s;" % (ind, r.randint(1, 5), lab)]
        if c < 0.66:
            return ["%sif (0) {" % ind, "%s    float d = 0.0f; volatile int q = 1; const int z = 2;" % ind,
                    "%s    sink = (int)d + q + z;" % ind, "%s}" % ind]
        if c < 0.7:
            v = self.visible()
            return ["%ssink += sizeof(%s) + %s;" % (ind, r.choice(v)[0] if v else "g1", r.choice(["E1", "gs.v", "gc"]))]
        if c < 0.74:
            return ["%ssink += gs.%s + ps->%s;" % (ind, r.choice("vc"), r.choice("vc"))]
        return self.assign(ind)

    def function(self, idx):
        r = self.r
        params = r.sample(["p", "v", "f", "s", "k"], r.randint(0, 3))
        ptypes = []
        for pn in params:
            ptypes.append("float %s" % pn if pn == "f" else "int %s" % pn)
        out = ["int fn%d(%s)" % (idx, ", ".join(ptypes) or "void"), "{"]
        self.scopes = [[(pn, "f" if pn == "f" else "i", True) for pn in params]]
        self.scopes.append([("g1", "i", True), ("gf", "f", True)])
        self.scopes.append([])
        taken = set(params) | {"g1", "gf"}
        out.append("    struct S ls; struct S *ps = &gs; int r = 0;")
        out.append("    ls.v = 1; ls.c = 2; ls.f = 1.0f; ls.a = 3;")
        self.scopes[-1] += [("r", "i", True)]
        if r.random() < 0.5:
            n = self.pick_name(taken | {"r"})
            out.append("    static int %s = 6;" % n)
            self.scopes[-1].append((n, "i", True))
        for _ in range(r.randint(2, 5)):
            out.extend(self.stmt(3, "    ", False))
        out.append("    return r + sink;")
        out.append("}")
        return "\n".join(out)

    def program(self):
        funcs = [self.function(i) for i in range(self.r.randint(1, 3))]
        calls = "".join(" + fn%d(%s)" % (i, ", ".join("1" for _ in range(f.split("(", 1)[1].split(")", 1)[0].count(",") + 1 if f.split("(", 1)[1].split(")", 1)[0] != "void" else 0)))
                        for i, f in enumerate(funcs))
        return GLOBALS + "\n".join(funcs) + "\nint main(int argc, char **argv) { return argc%s; }\n" % calls


DIRECTED = [
    GLOBALS + """\
int k = 2;
int f(int argc)
{
    int r = 0;
    { const int k = 3; int arr[k + 1]; arr[k] = argc; r += arr[k] + sizeof(arr) + sizeof(k); }
    { const int k = 4; switch (argc) { case k: r += 1; break; case k + 1: r += 2; break; default: r += k; } }
    { const int E1 = 9; int arr[E1]; arr[0] = 1; r += arr[0] + E1; }
    { const int g1 = 5; static int s[3] = { 1, 2, 3 }; r += s[1] + g1; }
    { const int gc = 2; enum { LOC = 4 }; r += gc + LOC; }
    return r + k;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int argc)
{
    static int st = 5;
    int r = 0;
    { volatile int st = 1; static int inner = 2; r += st + inner; }
    { float st = 2.0f; static float fin = 1.0f; r += (int)(st + fin); }
    { const int st = 3; static int ci[2] = { 1, 2 }; r += st + ci[1]; }
    { volatile int sink = 4; sink++; r += sink; }
    { float g1 = 1.0f; g1 += 1; r += (int)g1; }
    { volatile int ga = 1; r += ga; }
    { volatile int gs = 2; r += gs + sizeof(gs); }
    return r + st + sink + g1;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int v, float x, volatile int w)
{
    int r = 0;
    { volatile int v = 2; v += 3; r += v; }
    { float x = 1.0f; x += 1.0f; r += (int)x; }
    { volatile int w = 5; w++; r += w; }
    { const int v = 3; r += v; }
    { float v = 1.0f; { volatile int v = 2; { const int v = 3; r += v; } r += v; } r += (int)v; }
    for (volatile int v = 0; v < 3; v++) { float x = (float)v; r += (int)x; for (float x = 0; x < 2; x++) r += (int)x; }
    return r + v + (int)x + w;
}
int main(int argc, char **argv) { return f(argc, 2.0f, 3); }
""",
    GLOBALS + """\
int f(int n)
{
    int r = 0;
    switch (n) {
    case 0: { volatile int t = 1; r += t; goto done; }
    case 1: { float t = 2.0f; if (n) goto done; r += (int)t; }
    case 2: { const int t = 3; r += t; break; }
    default: { volatile int t = 4; for (;;) { t--; if (t < 0) break; if (t == 2) continue; r += t; } }
    }
    { volatile int u = 1;
again:
      u++; r += u; if (u < 4) goto again; }
done:
    { float u = 5.0f; r += (int)u; }
    return r;
}
int main(int argc, char **argv) { return f(argc); }
""",
    GLOBALS + """\
int f(int argc)
{
    int r = 0, i = 2;
    for (volatile int i = 0; i < 4; i++) r += i;
    for (volatile int i = 0; i < 4; i += 2) r += i;
    for (volatile int i = 8; i > 0; i >>= 1) r += i;
    for (volatile int i = 1; i < 100; i *= 3) r += i;
    for (volatile int i = 0; i < 4; i = i + 1) { volatile int j = i; j <<= 1; r += j; }
    for (volatile unsigned char i = 0; i < 4; i++) r += i;
    for (volatile long i = 0; i < 4; i++) r += (int)i;
    return r + i;
}
int main(int argc, char **argv) { return f(argc); }
""",
]
INVALID = [
    "int main(void) { int a = 1; volatile int a = 2; return a; }\n",
    "int main(void) { volatile int a = 1; int a = 2; return a; }\n",
    "int main(void) { static int a = 1; int a = 2; return a; }\n",
    "int main(void) { float a = 1; int a = 2; return a; }\n",
    "int main(void) { const int a = 1; { const int a = 2; a = 3; } return a; }\n",
    "int main(void) { for (const int i = 0; i < 2; i++) ; return 0; }\n",
    "int main(void) { { volatile int v = 1; } return v; }\n",
    "int f(int a) { { const int a = 1; a++; } return a; }\n int main(void){return f(1);}\n",
    "int f(int a) { { volatile int a = 1; a++; } int a2 = a; return a2; }\n int main(void){return f(1);}\n",
    "int f(int a) { volatile int a = 1; return a; }\n int main(void){return f(1);}\n",
    "int f(int a) { float a = 1.0f; return (int)a; }\n int main(void){return f(1);}\n",
    "int main(void) { { float f = 1.0f; f %= 2; } return 0; }\n",
    "int main(void) { { float f = 1.0f; return (int)(f << 1); } }\n",
    "int main(void) { { const int k = 3; int a[k]; k = 4; return a[0]; } }\n",
    "int main(void) { { const int k = 3; switch (1) { case k: case k: return 1; } } return 0; }\n",
    "int main(void) { { volatile int k = 3; switch (1) { case k: return 1; } } return 0; }\n",
    "int main(void) { { volatile int k = 3; static int s = k; return s; } }\n",
    "int main(void) { int a = 1; { float a = 2; int a = 3; return a; } }\n",
    "int main(void) { for (volatile int i = 0; i < 2; i++) { int i = 5; volatile int i = 6; } return 0; }\n",
    "int main(void) { goto l; { volatile int v = 1; l: return v; } }\n",
]


def run(compiler, src, flags, env_extra, wd):
    env = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT")}
    env.update(env_extra)
    out = wd / "t.mac"
    if out.exists():
        out.unlink()
    p = subprocess.run([compiler, str(wd / "t.c"), "-o", str(out)] + flags, env=env, text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
    mac = out.read_text(errors="replace").replace(str(wd), "W").split("\n", 1)[-1] if out.exists() else None
    err = p.stderr.replace(str(wd), "W")
    return p.returncode, p.stdout, err, mac


def check(idx, src, report):
    with tempfile.TemporaryDirectory(dir=str(WORK)) as w:
        wd = Path(w)
        (wd / "t.c").write_text(src)
        diffs = []
        flagsets = [[], ["-g"], ["-gline"], ["-fno-narrow"]]
        for flags in flagsets:
            old = run(OLD, src, flags, {}, wd)
            for env in ({}, {"DCC_BIND_AUDIT": "1"}):
                new = run(NEW, src, flags, env, wd)
                if new != old:
                    diffs.append((flags, env, old, new))
        if report:
            old = run(OLD, src, [], {"DCC_MIR_REPORT": "1"}, wd)
            new = run(NEW, src, [], {"DCC_MIR_REPORT": "1", "DCC_BIND_AUDIT": "1"}, wd)
            if new != old:
                diffs.append((["report"], {}, old, new))
        cl = subprocess.run(["clang", "-fsyntax-only", "-w", str(wd / "t.c")], stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL).returncode
        return idx, diffs, (old[0], cl)


def main():
    n = int(sys.argv[1])
    seed = int(sys.argv[2])
    mode = sys.argv[3] if len(sys.argv) > 3 else "valid"
    WORK.mkdir(parents=True, exist_ok=True)
    srcs = []
    if mode == "invalid":
        srcs = list(INVALID)
    elif mode == "directed":
        srcs = list(DIRECTED)
    else:
        for i in range(n):
            g = Gen(random.Random(seed * 100003 + i), False)
            srcs.append(g.program())
    bad = 0
    rcs = {}
    with ThreadPoolExecutor(max_workers=8) as ex:
        futs = [ex.submit(check, i, s, i % 4 == 0) for i, s in enumerate(srcs)]
        for f in futs:
            idx, diffs, rc = f.result()
            rcs[rc] = rcs.get(rc, 0) + 1
            if diffs:
                bad += 1
                path = WORK.parent / ("hunt-diff-%s-%d-%d.c" % (mode, seed, idx))
                path.write_text(srcs[idx])
                fl, env, old, new = diffs[0]
                print("DIFF", mode, seed, idx, fl, env, "rc", old[0], new[0], "mac-equal", old[3] == new[3],
                      "err-equal", old[2] == new[2], "->", path)
    print("programs", len(srcs), "diffs", bad, "histogram (dcc rc, clang rc)", rcs)


main()
