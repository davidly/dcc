#!/usr/bin/env python3
"""Random data-pointer local sweep: new compiler vs base, audit on/off, mac compare."""
import os
import random
import subprocess
import sys
from pathlib import Path

NEW = "/home/dave/dcc-wt/s2e3/dcc"
BASE = "/home/dave/dcc-wt/s2e3-base/dcc"
WORK = Path("/home/dave/dcc-plan/scratch/ptrsweep-work")
NAMES = ["p", "q", "r", "s", "t"]
PT = [("int", "ga"), ("char", "gc"), ("long", "gl"), ("unsigned", "gu"), ("short", "gs")]
FLAGSETS = [(), ("-g",), ("-fno-narrow",), ("-gline",), ("-fstack-check",)]
PRE = ("struct S { int a; char b; long c; struct S *n; };\n"
       "int ga[8]; char gc[8]; long gl[8]; unsigned gu[8]; short gs[8];\n"
       "struct S gv[4]; int g;\nint sink(int *p);\n")


class Gen:
    def __init__(self, rng):
        self.r = rng
        self.scopes = [[]]
        self.lines = []
        self.depth = 0

    def ptrs(self):
        out = {}
        for sc in self.scopes:
            for n, t in sc:
                out[n] = t
        return out

    def emit(self, text):
        self.lines.append("    " * (self.depth + 1) + text)

    def rv(self, n, t):
        r = self.r.random()
        if t == "struct S":
            return self.r.choice(["%s->a", "%s->b", "%s->c", "%s[1].a", "(*%s).a"]) % n
        if r < 0.3:
            return "*%s" % n
        if r < 0.5:
            return "%s[%d]" % (n, self.r.randint(0, 2))
        if r < 0.65:
            return "*(%s + %d)" % (n, self.r.randint(0, 2))
        if r < 0.8:
            return "*%s++" % n
        return "*%s" % n

    def stmt(self, budget):
        k = self.r.random()
        ps = self.ptrs()
        if budget <= 0 or k < 0.25:
            if not ps:
                self.emit("g++;")
                return
            n = self.r.choice(sorted(ps))
            t = ps[n]
            a = self.r.random()
            if a < 0.4:
                self.emit("g += (int)(%s);" % self.rv(n, t))
            elif a < 0.7:
                lhs = self.rv(n, t)
                if "++" in lhs:
                    lhs = "*%s" % n
                self.emit("%s = %d;" % (lhs, self.r.randint(0, 9)))
            elif a < 0.85:
                self.emit("%s++;" % n)
            else:
                self.emit("%s = %s;" % (n, n))
        elif k < 0.55:
            t, arr = self.r.choice(PT + [("struct S", "gv")])
            n = self.r.choice(NAMES)
            init = self.r.choice(["%s" % arr, "&%s[%d]" % (arr, self.r.randint(0, 2))])
            decl = "%s *%s = %s" % (t, n, init)
            decls = [(n, t)]
            if self.r.random() < 0.3:
                t2, a2 = self.r.choice(PT)
                n2 = self.r.choice([x for x in NAMES if x != n])
                decl += ", *%s = %s" % (n2, a2)
                decls.append((n2, t2))
            self.emit(decl + ";")
            self.scopes[-1].extend(decls)
            if self.r.random() < 0.5:
                self.stmt(0)
        elif k < 0.75:
            t, arr = self.r.choice(PT)
            n = self.r.choice(NAMES)
            self.scopes.append([(n, t)])
            self.emit("for (%s *%s = %s; %s < %s + 3; %s++)" % (t, n, arr, n, arr, n))
            self.depth += 1
            if self.r.random() < 0.5:
                self.stmt(0)
            else:
                self.depth -= 1
                self.emit("{")
                self.block(budget - 1)
                self.emit("}")
                self.depth += 1
            self.depth -= 1
            self.scopes.pop()
        elif k < 0.9:
            self.emit("{")
            self.block(budget - 1)
            self.emit("}")
        else:
            self.emit("if (g > %d) {" % self.r.randint(0, 5))
            self.block(budget - 1)
            self.emit("} else {")
            self.block(budget - 1)
            self.emit("}")

    def block(self, budget):
        self.scopes.append([])
        self.depth += 1
        for _ in range(self.r.randint(1, 3)):
            self.stmt(budget - 1)
        self.depth -= 1
        self.scopes.pop()

    def program(self):
        for _ in range(self.r.randint(2, 5)):
            self.stmt(3)
        body = "\n".join(self.lines)
        return PRE + "int main(int argc, char **argv)\n{\n    int i = argc, n = 2;\n" + body + "\n    return g + i + n;\n}\n"


def run(cmd, env_extra, path, out, flags):
    env = dict(os.environ)
    env.pop("DCC_BIND_AUDIT", None)
    env.update(env_extra)
    p = subprocess.run([cmd, str(path), "-S", "-o", str(out)] + list(flags),
                       env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    mac = Path(out).read_text(errors="replace").split("\n", 1)[-1] if Path(out).exists() else ""
    return p.returncode, mac, p.stderr


def main():
    count = int(sys.argv[1])
    seed0 = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    WORK.mkdir(exist_ok=True)
    bad = fail = 0
    for s in range(seed0, seed0 + count):
        src = Gen(random.Random(s)).program()
        path = WORK / ("p%d.c" % s)
        path.write_text(src)
        flags = FLAGSETS[s % len(FLAGSETS)]
        for f in (WORK / "b.mac", WORK / "n.mac", WORK / "a.mac"):
            f.unlink(missing_ok=True)
        rb, mb, eb = run(BASE, {}, path, WORK / "b.mac", flags)
        rn, mn, en = run(NEW, {}, path, WORK / "n.mac", flags)
        ra, ma, ea = run(NEW, {"DCC_BIND_AUDIT": "1"}, path, WORK / "a.mac", flags)
        problems = []
        if not (rb == rn == ra):
            problems.append("rc %d/%d/%d" % (rb, rn, ra))
        if mb != mn:
            problems.append("mac new")
        if mb != ma:
            problems.append("mac audit")
        if "internal error" in en + ea or "identity pass and M1" in en + ea:
            problems.append("internal error")
        if rb != 0:
            fail += 1
        if problems:
            bad += 1
            print("BAD seed=%d flags=%s: %s" % (s, flags, ", ".join(problems)))
        else:
            path.unlink()
    print("ptrsweep: %d programs, %d bad, %d base-rejected" % (count, bad, fail))


main()
