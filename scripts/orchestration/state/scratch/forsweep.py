#!/usr/bin/env python3
"""Random tag/block/for-init sweep: new compiler vs base, audit on, mac compare."""
import os
import random
import subprocess
import sys
from pathlib import Path

NEW = "/home/dave/dcc-wt/s2e1/dcc"
BASE = "/home/dave/dcc-wt/s2e1-base/dcc"
WORK = Path("/home/dave/dcc-plan/scratch/forsweep-work")
NAMES = ["i", "j", "k", "n", "g"]
TYPES = ["int", "int", "int", "char", "short", "unsigned char", "unsigned", "long",
         "int *", "volatile int", "const int", "float"]
FLAGSETS = [(), ("-g",), ("-fno-narrow",), ("-gline",), ("-fstack-check",)]


class Gen:
    def __init__(self, rng):
        self.r = rng
        self.scopes = [[("g", "int")]]
        self.lines = []
        self.depth = 0
        self.tags = 0

    def vars(self):
        out = {}
        for sc in self.scopes:
            for n, t in sc:
                out[n] = t
        return out

    def val(self):
        vs = [(n, t) for n, t in self.vars().items() if t not in ("float",) and "*" not in t]
        if not vs or self.r.random() < 0.2:
            return str(self.r.randint(0, 5))
        return self.r.choice(vs)[0]

    def expr(self):
        k = self.r.random()
        if k < 0.3:
            return self.val()
        if k < 0.5:
            return "%s + %s" % (self.val(), self.val())
        if k < 0.65:
            return "(%s ? %s : %s)" % (self.val(), self.val(), self.val())
        if k < 0.8:
            return "(%s && %s)" % (self.val(), self.val())
        if k < 0.9:
            return "(%s || %s)" % (self.val(), self.val())
        return "(%s, %s)" % (self.val(), self.val())

    def emit(self, text):
        self.lines.append("    " * (self.depth + 1) + text)

    def assign(self):
        vs = [(n, t) for n, t in self.vars().items()
              if "*" not in t and not t.startswith("const")]
        if not vs:
            return
        n, t = self.r.choice(vs)
        if t == "float":
            self.emit("%s = (float)(%s);" % (n, self.expr()))
        else:
            self.emit("%s %s %s;" % (n, self.r.choice(["=", "+=", "-="]), self.expr()))
        self.emit("sink(%s);" % n) if self.r.random() < 0.2 and t != "float" else None

    def declarator(self):
        n = self.r.choice(NAMES)
        t = self.r.choice(TYPES)
        if t == "int *":
            init = "&g"
        elif t == "float":
            init = "(float)(%s)" % self.expr()
        else:
            init = self.expr()
        return n, t, init

    def block(self, budget):
        self.scopes.append([])
        self.depth += 1
        for _ in range(self.r.randint(1, 3)):
            self.stmt(budget - 1)
        self.depth -= 1
        self.scopes.pop()

    def stmt(self, budget):
        k = self.r.random()
        if budget <= 0 or k < 0.3:
            self.assign()
        elif k < 0.5:
            n, t, init = self.declarator()
            decls = [(n, t)]
            text = "%s %s = %s" % (t, n, init)
            if self.r.random() < 0.2 and t in ("int", "char", "long"):
                n2 = self.r.choice([x for x in NAMES if x != n])
                text += ", %s = %s" % (n2, self.expr())
                decls.append((n2, t))
            self.emit(text + ";")
            self.scopes[-1].extend(decls)
        elif k < 0.75:
            n, t, init = self.declarator()
            decls = [(n, t)]
            head = "%s %s = %s" % (t, n, init)
            if self.r.random() < 0.3 and t in ("int", "char", "long", "short"):
                n2 = self.r.choice([x for x in NAMES if x != n])
                head += ", %s = %s" % (n2, self.expr())
                decls.append((n2, t))
            self.scopes.append(list(decls))
            cond = "%s < %s" % (n, self.r.choice(["3", "4", "(%s)" % self.expr()])) \
                if "*" not in t and t not in ("float",) else "%s < 3" % ("g")
            step = "%s++" % n if "*" not in t and t != "float" else "g++"
            if t.startswith("const"):
                cond, step = "g < 3", "g++"
            self.emit("for (%s; %s; %s)" % (head, cond, step))
            self.depth += 1
            if self.r.random() < 0.5:
                self.assign()
            else:
                self.depth -= 1
                self.emit("{")
                self.block(budget - 1)
                self.emit("}")
                self.depth += 1
            self.depth -= 1
            self.scopes.pop()
        elif k < 0.85:
            self.emit("{")
            self.block(budget - 1)
            self.emit("}")
        elif k < 0.92:
            self.emit("if (%s) {" % self.expr())
            self.block(budget - 1)
            self.emit("} else {")
            self.block(budget - 1)
            self.emit("}")
        elif k < 0.96:
            self.emit("while (%s && g < 3) {" % self.val())
            self.block(budget - 1)
            self.emit("g++; }")
        else:
            self.tags += 1
            self.emit("{ struct T%d { int x; } s%d = { 1 }; sink(&s%d.x); }" %
                      (self.tags, self.tags, self.tags))

    def program(self):
        body = []
        self.lines = []
        for _ in range(self.r.randint(2, 5)):
            self.stmt(3)
        body = "\n".join(self.lines)
        return ("int g;\nint sink(int *p);\nint main(int argc, char **argv)\n{\n    int i = argc, n = 2;\n"
                + body + "\n    return g + i + n;\n}\n")


def run(cmd, env_extra, path, out):
    env = dict(os.environ)
    env.pop("DCC_BIND_AUDIT", None)
    env.update(env_extra)
    p = subprocess.run([cmd, str(path), "-S", "-o", str(out)] + list(cmd_flags),
                       env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    mac = Path(out).read_text(errors="replace").split("\n", 1)[-1] if Path(out).exists() else ""
    return p.returncode, mac, p.stderr


cmd_flags = ()


def main():
    global cmd_flags
    count = int(sys.argv[1])
    seed0 = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    WORK.mkdir(exist_ok=True)
    bad = 0
    ids = 0
    for s in range(seed0, seed0 + count):
        rng = random.Random(s)
        src = Gen(rng).program()
        path = WORK / ("p%d.c" % s)
        path.write_text(src)
        cmd_flags = FLAGSETS[s % len(FLAGSETS)]
        rb, mb, eb = run(BASE, {}, path, WORK / "b.mac")
        rn, mn, en = run(NEW, {}, path, WORK / "n.mac")
        ra, ma, ea = run(NEW, {"DCC_BIND_AUDIT": "1"}, path, WORK / "a.mac")
        problems = []
        if not (rb == rn == ra):
            problems.append("rc %d/%d/%d" % (rb, rn, ra))
        if mb != mn:
            problems.append("mac new")
        if mb != ma:
            problems.append("mac audit")
        if "internal error" in en + ea:
            problems.append("internal error")
        if problems:
            bad += 1
            print("BAD seed=%d flags=%s: %s" % (s, cmd_flags, ", ".join(problems)))
            if eb.strip() == "" or rb == 0:
                pass
        else:
            path.unlink()
    print("sweep done: %d programs, %d bad" % (count, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
