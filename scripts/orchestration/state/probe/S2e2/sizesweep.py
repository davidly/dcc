#!/usr/bin/env python3
"""S2e2 sweep: forsweep.Gen plus sizeof(x), sizeof x, sizeof(a[i]) and member bases that nested locals hide.

Compares the new compiler (audit off and on) with the parent; never committed."""
import os
import random
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, "/home/dave/dcc-plan/scratch")
import forsweep  # noqa: E402

NEW = "/home/dave/dcc-wt/s2e2/dcc"
BASE = "/home/dave/dcc-wt/s2e2-base/dcc"
WORK = Path("/home/dave/dcc-plan/probe/S2e2/sizesweep-work")
FLAGSETS = [(), ("-g",), ("-fno-narrow",), ("-gline",), ("-fstack-check",)]
HIDERS = ["arr", "ptr", "vla", "pa", "lp", "ls", "i", "n", "g"]
OUTER = {"arr": "a", "ptr": "p", "vla": "a", "pa": "a", "lp": "s", "ls": "s", "i": "i", "n": "i", "g": "i"}


class SGen(forsweep.Gen):
    def __init__(self, rng):
        super().__init__(rng)
        forsweep.NAMES[:] = HIDERS[:]

    def vars(self):
        out = super().vars()
        return {n: t for n, t in out.items()}

    def shadowed(self, name):
        for sc in self.scopes[1:]:
            for n, _ in sc:
                if n == name:
                    return True
        return False

    def sizeof_stmt(self):
        r = self.r
        name = r.choice(HIDERS)
        scoped = [n for sc in self.scopes[1:] for n, _ in sc if n in HIDERS]
        if scoped and r.random() < 0.7:
            name = r.choice(scoped)
        form = r.random()
        shadow = self.shadowed(name)
        kind = OUTER[name]
        if form < 0.35:
            self.emit("g += (int)sizeof(%s);" % name)
        elif form < 0.5:
            self.emit("g += (int)sizeof %s;" % name)
        elif form < 0.75 and kind == "a" and not shadow:
            self.emit("g += (int)sizeof(%s[%s]);" % (name, r.choice(["0", "1", "i & 1"])))
        elif form < 0.85 and kind == "a" and not shadow:
            self.emit("g += (int)sizeof(%s[0]) + (int)sizeof %s[1];" % (name, name))
        elif kind == "s" and not shadow:
            if name == "ls":
                self.emit("g += ls.fx + (int)sizeof(ls.fy) + (int)sizeof ls;")
            else:
                self.emit("g += lp->fx + (int)sizeof(lp->fy) + (int)sizeof(*lp);")
        else:
            self.emit("g += (int)sizeof(%s) + (int)sizeof(int);" % name)

    def stmt(self, budget):
        if self.r.random() < 0.25:
            self.sizeof_stmt()
        else:
            super().stmt(budget)

    def program(self):
        self.lines = []
        for _ in range(self.r.randint(2, 5)):
            self.stmt(3)
        body = "\n".join(self.lines)
        return ("struct S { int fx; int fy; };\nint g;\nint arr[4];\nint *ptr;\nint sink(int *p);\n"
                "int main(int argc, char **argv)\n{\n    int i = argc, n = 2;\n"
                "    int vla[argc + 2];\n    int pa[3];\n    struct S ls;\n    struct S *lp = &ls;\n"
                "    ls.fx = 1; ls.fy = 2; vla[0] = 0; pa[0] = 0;\n"
                + body + "\n    return g + i + n + vla[0] + pa[0];\n}\n")


def run(cmd, env_extra, path, out, flags):
    env = dict(os.environ)
    env.pop("DCC_BIND_AUDIT", None)
    env.update(env_extra)
    p = subprocess.run([cmd, str(path), "-S", "-o", str(out)] + list(flags), cwd=str(Path(cmd).parent),
                       env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    mac = Path(out).read_text(errors="replace").split("\n", 1)[-1] if Path(out).exists() else ""
    return p.returncode, mac, p.stderr


def main():
    count = int(sys.argv[1])
    seed0 = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    WORK.mkdir(exist_ok=True)
    bad = ok = rejected = 0
    for s in range(seed0, seed0 + count):
        rng = random.Random(s)
        src = SGen(rng).program()
        path = WORK / ("p%d.c" % s)
        path.write_text(src)
        flags = FLAGSETS[s % len(FLAGSETS)]
        tag = os.getpid()
        rb, mb, eb = run(BASE, {}, path, WORK / ("b%d.mac" % tag), flags)
        rn, mn, en = run(NEW, {}, path, WORK / ("n%d.mac" % tag), flags)
        ra, ma, ea = run(NEW, {"DCC_BIND_AUDIT": "1"}, path, WORK / ("a%d.mac" % tag), flags)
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
            print("BAD seed=%d flags=%s: %s" % (s, flags, ", ".join(problems)))
        else:
            path.unlink()
            if rb == 0:
                ok += 1
            else:
                rejected += 1
    print("sweep done: %d programs, %d identical ok, %d identically rejected, %d BAD" % (count, ok, rejected, bad))


main()
