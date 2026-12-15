#!/usr/bin/env python3
"""S4a0 hunt: parent compiler vs the new compiler on loops with object merges next to hiding declarations.

usage: hunt4.py N SEED [valid|mutate|directed]
Every program is compiled with the parent and the new compiler (plain, -g, -gline, -fno-narrow, -fstack-check, and
DCC_BIND_AUDIT=1 plain/-fno-narrow); .MAC (line 1 excluded), stdout, stderr and rc must agree, and no `#d<digit>` may
appear in the new output. The new compiler also runs with DCC_BIND_STATS=1 DCC_BIND_AUDIT=1 to total the OM counters.
valid programs hide same-spelled outer objects with every declaration kind inside while / do-while / non-constant-trip
and constant-trip for loops, nested loops, switch/goto/continue, for-init hiders (also with enum/struct tag spans),
hiders after the loop, sibling blocks, multi-declarator spans, anonymous tags, statics, inline helpers.
mutate programs carry one random token-level mutation (invalid ones: the diagnostics must agree).
"""
import os
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

NEW = os.environ.get("HUNT_NEW", "/home/dave/dcc-wt/s4a0/dcc")
OLD = os.environ.get("HUNT_OLD", "/home/dave/dcc-wt/s4a0-base/dcc")
NEWROOT = str(Path(NEW).parent)
OLDROOT = str(Path(OLD).parent)
WORK = Path(os.environ.get("HUNT_WORK", "/home/dave/dcc-plan/probe/S4a0/hunt-work"))
OUT = WORK.parent
FLAGSETS = [[], ["-g"], ["-gline"], ["-fno-narrow"], ["-fstack-check"]]

GLOBALS = """\
struct S { int x; int y; };
union U { int i; char c[4]; };
enum { E1 = 3, E2 = 5 };
int g[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int acc;
volatile int vsink;
int fnh(int v) { return v + 1; }
static inline int inl(int v) { int s = 0; int j; for (j = 0; j < v; j++) s += j; return s; }
"""

POOL = ["a", "b", "c", "d"]
RESIDUE = bool(os.environ.get("HUNT_RESIDUE"))


class Gen:
    def __init__(self, rnd):
        self.r = rnd
        self.n = 0
        self.scopes = []
        self.depth = 0
        self.loops = 0       # loops open (continue/break legal when > 0)
        self.vla_top = False

    def uid(self):
        self.n += 1
        return self.n

    def visible(self):
        seen = {}
        for sc in self.scopes:
            seen.update(sc)
        return seen

    # --- declarations: (declaration text, init statements, {name: kind}) --------------------------------------------
    def decl(self, name, in_for=False):
        """A declaration of a random kind named `name` (kind: i c l f vi p a v s ci st fp row un)."""
        r = self.r
        k = r.randrange(100)
        u = self.uid()
        v = r.randrange(1, 4)
        if RESIDUE and not in_for and r.randrange(100) < 30:
            k = r.choice([85, 88, 83])
        if in_for:
            # for-init hiders: initialised scalars and pointers, with or without a tag-defining span
            c = r.randrange(7)
            if c == 0:
                return "int %s = %d" % (name, v), [], {name: "i"}
            if c == 1:
                return "char %s = %d" % (name, v), [], {name: "c"}
            if c == 2:
                return "long %s = %d" % (name, v), [], {name: "l"}
            if c == 3:
                return "int *%s = &g[%d]" % (name, v), [], {name: "p"}
            if c == 4:
                return "float %s = %d.5f" % (name, v), [], {name: "f"}
            if c == 5:
                return "enum { Q%d = %d } %s = Q%d" % (u, v, name, u), [], {name: "i"}
            return "volatile int %s = %d" % (name, v), [], {name: "vi"}
        if k < 17:
            return "int %s = %d;" % (name, v), [], {name: "i"}
        if k < 24:
            return "char %s = %d;" % (name, v), [], {name: "c"}
        if k < 30:
            return "long %s = %d;" % (name, v), [], {name: "l"}
        if k < 36:
            return "float %s = %d.5f;" % (name, v), [], {name: "f"}
        if k < 41:
            return "volatile int %s = %d;" % (name, v), [], {name: "vi"}
        if k < 51:
            return "int *%s = &g[%d];" % (name, v), [], {name: "p"}
        if k < 58:
            return "int %s[4] = { 1, 2, 3, 4 };" % name, [], {name: "a"}
        if k < 65 and not (self.depth == 0):
            return "int %s[n];" % name, ["%s[0] = 1; %s[1] = 2; %s[2] = 3;" % (name, name, name)], {name: "v"}
        if k < 70:
            return "struct S %s = { 1, 2 };" % name, [], {name: "s"}
        if k < 73:
            return "const int %s = %d;" % (name, v), [], {name: "ci"}
        if k < 77:
            return "static int %s = %d;" % (name, v), [], {name: "st"}
        if k < 80:
            return "enum { Q%d = %d } %s = Q%d;" % (u, v, name, u), [], {name: "i"}
        if k < 82:
            return "struct T%d { int q; } %s = { 1 };" % (u, name), [], {name: "t%d" % u}
        if k < 84:
            return "struct { int q; } %s = { 1 };" % name, [], {name: "an"}
        if k < 87:
            return "int (*%s)(int) = fnh;" % name, [], {name: "fp"}
        if k < 90:
            return "int (*%s)[4] = &garr[1];" % name, [], {name: "row"}
        if k < 92:
            return "union U %s;" % name, ["%s.i = %d;" % (name, v)], {name: "un"}
        if k < 96:
            n2, n3 = self.fresh2(name)
            return ("int %s = %d, *%s = &g[2], %s[2];" % (name, v, n2, n3),
                    ["%s[0] = 1; %s[1] = 2;" % (n3, n3)], {name: "i", n2: "p", n3: "a"})
        return "register int %s = %d;" % (name, v), [], {name: "i"}

    def fresh2(self, name):
        others = [p for p in POOL + ["e"] if p != name]
        self.r.shuffle(others)
        return others[0], others[1]

    def op(self, name, kind):
        r = self.r
        v = r.randrange(1, 4)
        if kind in ("i", "c", "l", "vi", "st"):
            return r.choice(["acc += %s;" % name, "%s = %s + %d;" % (name, name, v),
                             "acc += %s; %s++;" % (name, name)])
        if kind == "f":
            return r.choice(["acc += (int)%s;" % name, "%s = %s + 1.5f;" % (name, name)])
        if kind == "ci":
            return "acc += %s;" % name
        if kind == "p":
            return r.choice(["acc += %s[1];" % name, "%s[2] = acc;" % name, "acc += *%s;" % name])
        if kind in ("a", "v"):
            return r.choice(["acc += %s[1];" % name, "%s[2] = acc;" % name])
        if kind == "s":
            return r.choice(["acc += %s.x;" % name, "%s.y = acc;" % name])
        if kind.startswith("t"):
            return "acc += %s.q;" % name
        if kind == "an":
            return "acc += %s.q;" % name
        if kind == "fp":
            return "acc += %s(%d);" % (name, v)
        if kind == "row":
            return "acc += (*%s)[%d];" % (name, v % 4)
        if kind == "un":
            return "acc += %s.i;" % name
        return ";"

    def ops(self, count=1):
        vis = self.visible()
        names = sorted(vis)
        out = []
        for _ in range(count):
            nm = self.r.choice(names)
            out.append(self.op(nm, vis[nm]))
        return " ".join(out)

    # --- statements --------------------------------------------------------------------------------------------------
    def block(self, lines, ind, items, is_loop_body=False):
        self.scopes.append({})
        self.depth += 1
        pad = "    " * ind
        lines.append(pad + "{")
        names_here = set()
        for _ in range(items):
            c = self.r.randrange(100)
            if c < 30:
                nm = self.r.choice(POOL + ["e"])
                if nm in names_here:
                    continue
                names_here.add(nm)
                text, inits, kinds = self.decl(nm)
                for n2 in kinds:
                    names_here.add(n2)
                if any(n2 in self.scopes[-1] for n2 in kinds):
                    continue
                lines.append(pad + "    " + text)
                for i in inits:
                    lines.append(pad + "    " + i)
                self.scopes[-1].update(kinds)
            else:
                self.stmt(lines, ind + 1)
        lines.append(pad + "}")
        self.depth -= 1
        self.scopes.pop()

    def loop_body(self, lines, ind, extra=""):
        self.loops += 1
        self.block(lines, ind, self.r.randrange(1, 5), True)
        self.loops -= 1

    def stmt(self, lines, ind):
        r = self.r
        pad = "    " * ind
        c = r.randrange(100)
        if self.depth >= 4:
            c = r.randrange(40)
        vis = self.visible()
        if c < 28 and vis:
            lines.append(pad + self.ops(r.randrange(1, 3)))
            return
        if c < 33 and self.loops:
            lines.append(pad + r.choice(["if (acc & 64) continue;", "if (acc & 128) break;"]))
            return
        if c < 36:
            lines.append(pad + "if (acc > 1000000) goto Lend;")
            return
        if c < 40:
            lines.append(pad + "acc += inl(%d);" % r.randrange(1, 4))
            return
        if c < 52:   # while
            t = "t%d" % self.uid()
            lines.append(pad + "{ int %s = 0;" % t)
            lines.append(pad + "  while (%s < %d) { %s++;" % (t, r.randrange(1, 3), t))
            self.loop_body(lines, ind + 1)
            lines.append(pad + "  } }")
            return
        if c < 60:   # do-while
            t = "t%d" % self.uid()
            lines.append(pad + "{ int %s = 0;" % t)
            lines.append(pad + "  do { %s++;" % t)
            self.loop_body(lines, ind + 1)
            lines.append(pad + "  } while (%s < %d); }" % (t, r.randrange(1, 3)))
            return
        if c < 72:   # for with a plain counter, constant or non-constant trip
            i = "i%d" % self.uid()
            bound = r.choice(["n", "n", "2", "3", "1"])
            lines.append(pad + "for (int %s = 0; %s < %s; %s++)" % (i, i, bound, i))
            self.loop_body(lines, ind)
            return
        if c < 85:   # for with a hiding for-init
            nm = r.choice(POOL + ["e"])
            text, _, kinds = self.decl(nm, in_for=True)
            kind = kinds[nm]
            cond = {"p": "%s < &g[%d]" % (nm, 4), "f": "%s < 3.0f" % nm}.get(kind, "%s < %s" % (nm, r.choice(["n", "5", "6"])))
            step = {"p": "%s++" % nm, "f": "%s = %s + 1.0f" % (nm, nm)}.get(kind, "%s++" % nm)
            lines.append(pad + "for (%s; %s; %s)" % (text, cond, step))
            self.scopes.append(kinds)
            self.depth += 1
            self.loop_body(lines, ind)
            self.depth -= 1
            self.scopes.pop()
            return
        if c < 91:   # if / else
            lines.append(pad + "if (acc & %d)" % r.choice([1, 2, 4]))
            self.block(lines, ind, r.randrange(1, 4))
            if r.randrange(2):
                lines.append(pad + "else")
                self.block(lines, ind, r.randrange(1, 4))
            return
        if c < 96:   # switch with a loop in a case
            lines.append(pad + "switch (n & 1) {")
            lines.append(pad + "case 0:")
            self.block(lines, ind + 1, r.randrange(1, 4))
            lines.append(pad + "    break;")
            lines.append(pad + "default:")
            self.block(lines, ind + 1, r.randrange(1, 4))
            lines.append(pad + "}")
            return
        self.block(lines, ind, r.randrange(1, 5))

    def function(self, idx):
        r = self.r
        lines = ["int fn%d(int n, int *pp)" % idx, "{"]
        self.scopes = [{"n": "i", "pp": "p"}]
        self.depth = 0
        top = {}
        for nm in r.sample(POOL, r.randrange(1, 4)):
            text, inits, kinds = self.decl(nm)
            if any(k in ("v",) for k in kinds.values()):
                text, inits, kinds = "int %s = 1;" % nm, [], {nm: "i"}
            lines.append("    " + text)
            for i in inits:
                lines.append("    " + i)
            top.update(kinds)
        self.scopes.append(top)
        self.depth = 1
        for _ in range(r.randrange(2, 6)):
            self.stmt(lines, 1)
        lines.append("Lend:")
        lines.append("    return acc;")
        lines.append("}")
        return "\n".join(lines)

    def program(self):
        parts = ["#include <stdio.h>", GLOBALS]
        nf = self.r.randrange(1, 3)
        for i in range(nf):
            parts.append(self.function(i))
        parts.append("int main(void)\n{\n    int arr[3] = { 1, 2, 3 };\n    printf(\"%d\\n\", fn0(3, arr));\n    return 0;\n}\n")
        return "\n".join(parts)


def run(comp, wd, flags, env):
    e = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS")}
    e.update(env)
    root = NEWROOT if comp == NEW else OLDROOT
    out = wd / ("o-%s.mac" % ("n" if comp == NEW else "o"))
    if out.exists():
        out.unlink()
    try:
        p = subprocess.run([comp, "-I" + root, *flags, str(wd / "t.c"), "-o", str(out)], env=e, cwd=str(wd),
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
        rc, so, se = p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired:
        rc, so, se = 124, b"", b"timeout"
    mac = b""
    if out.exists():
        mac = out.read_bytes().split(b"\n", 1)[-1]
    se = b"\n".join(l for l in se.replace(str(wd).encode(), b"W").split(b"\n") if not l.startswith(b"; BIND-STATS"))
    return rc, so, se, mac


def stats(wd):
    e = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS")}
    e["DCC_BIND_STATS"] = "1"
    e["DCC_BIND_AUDIT"] = "1"
    tot = {}
    try:
        p = subprocess.run([NEW, "-I" + NEWROOT, str(wd / "t.c"), "-o", str(wd / "o-s.mac")], env=e, cwd=str(wd),
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
    except subprocess.TimeoutExpired:
        return tot
    for line in p.stderr.decode(errors="replace").splitlines():
        m = re.match(r"^; BIND-STATS fn=\S+((?: [A-Za-z0-9_.]+=\d+)*)\s*$", line)
        if m:
            for it in m.group(1).split():
                k, _, v = it.partition("=")
                if k.startswith("OM.") or "objmerge" in k or k in ("M2.merge_to_load", "S2c2.id_m1_agree"):
                    tot[k] = tot.get(k, 0) + int(v)
    return tot


def check(idx, src, tag):
    with tempfile.TemporaryDirectory(dir=str(WORK)) as w:
        wd = Path(w)
        (wd / "t.c").write_text(src)
        diffs = []
        leaks = 0
        base_old = None
        for flags in FLAGSETS:
            old = run(OLD, wd, flags, {})
            new = run(NEW, wd, flags, {})
            if flags == []:
                base_old = old
            if new != old:
                diffs.append((flags, {}, old, new))
            if re.search(rb"#d[0-9]", new[1] + new[2] + new[3]):
                leaks += 1
        for flags in ([], ["-fno-narrow"]):
            env = {"DCC_BIND_AUDIT": "1"}
            old = run(OLD, wd, flags, env)
            new = run(NEW, wd, flags, env)
            if new != old:
                diffs.append((flags, env, old, new))
            if re.search(rb"#d[0-9]", new[1] + new[2] + new[3]):
                leaks += 1
        cl = subprocess.run(["clang", "-fsyntax-only", "-w", str(wd / "t.c")], stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL).returncode
        st = stats(wd)
        return idx, diffs, leaks, (base_old[0], cl), st


def mutate(rnd, src):
    head, _, rest = src.partition("int fn0")
    rest = "int fn0" + rest
    lines = rest.split("\n")
    i = rnd.randrange(len(lines))
    ln = lines[i]
    k = rnd.randrange(6)
    if k == 0:
        pos = [m.start() for m in re.finditer(r"[;{}]", ln)]
        if pos:
            p = rnd.choice(pos)
            ln = ln[:p] + ln[p + 1:]
    elif k == 1:
        lines.insert(i, ln)         # same-scope redeclaration
    elif k == 2:
        names = re.findall(r"\b[A-Za-z_]\w*\b", ln)
        if names:
            ln = ln.replace(rnd.choice(names), rnd.choice(POOL + ["g", "acc", "n"]), 1)
    elif k == 3:
        pos = [m.start() for m in re.finditer(r",", ln)]
        if pos:
            p = rnd.choice(pos)
            ln = ln[:p] + ln[p + 1:]
    elif k == 4:
        p = rnd.randrange(len(ln) + 1)
        ln = ln[:p] + rnd.choice([" ; ", " , ", " } ", " { ", " = "]) + ln[p:]
    else:
        ln = ""
    lines[i] = ln
    return head + "\n".join(lines)


def longnames(rnd, src):
    """Rename the generator's one-letter objects to names of 28..62 characters."""
    length = rnd.randrange(28, 63)
    def sub(m):
        return "n" * (length - 2) + "_" + m.group(0)
    return re.sub(r"\b[a-e]\b", sub, src)


def main():
    n = int(sys.argv[1])
    seed = int(sys.argv[2])
    mode = sys.argv[3] if len(sys.argv) > 3 else "valid"
    WORK.mkdir(parents=True, exist_ok=True)
    if mode == "mutate":
        srcs = [mutate(random.Random(seed * 7919 + i), Gen(random.Random(seed * 100003 + i)).program()) for i in range(n)]
    elif mode == "long":
        srcs = [longnames(random.Random(seed + i), Gen(random.Random(seed * 100003 + i)).program()) for i in range(n)]
    elif mode == "longmut":
        srcs = [longnames(random.Random(seed + i), mutate(random.Random(seed * 7919 + i), Gen(random.Random(seed * 100003 + i)).program())) for i in range(n)]
    elif mode == "directed":
        srcs = [Path(a).read_text() for a in sys.argv[4:]]
    else:
        srcs = [Gen(random.Random(seed * 100003 + i)).program() for i in range(n)]
    bad = leaks = 0
    rcs = {}
    totals = {}
    flagged = 0
    with ThreadPoolExecutor(max_workers=int(os.environ.get("HUNT_JOBS", "6"))) as ex:
        futs = [ex.submit(check, i, s, mode) for i, s in enumerate(srcs)]
        for f in futs:
            idx, diffs, lk, rc, st = f.result()
            rcs[rc] = rcs.get(rc, 0) + 1
            leaks += lk
            for k, v in st.items():
                totals[k] = totals.get(k, 0) + v
            if any(k.startswith("OM.id_unbound") or k.startswith("OM.hider_ineligible") or k.startswith("OM.range_cut") or k.startswith("OM.long_name")
                   for k in st):
                flagged += 1
                (OUT / ("flag-%s-%d-%d.c" % (mode, seed, idx))).write_text(srcs[idx])
            if diffs:
                bad += 1
                path = OUT / ("diff-%s-%d-%d.c" % (mode, seed, idx))
                path.write_text(srcs[idx])
                fl, env, old, new = diffs[0]
                print("DIFF", mode, seed, idx, fl, env, "rc", old[0], new[0], "mac-equal", old[3] == new[3],
                      "out-equal", old[1] == new[1], "err-equal", old[2] == new[2], "->", path)
            if lk:
                print("LEAK", mode, seed, idx)
    print("programs", len(srcs), "diffs", bad, "leaks", leaks, "flagged", flagged, "histogram (dcc rc, clang rc)", rcs)
    print("totals", totals)


main()
