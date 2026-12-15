#!/usr/bin/env python3
"""S4a0 pruned/invisible-hider hunt: usage hunt_pruned.py N SEED.

Every program has all four trigger conditions: (1) a plain outer object (parameter or function-level), (2) an older
eligible aliased block hider of the same spelling, (3) a newer same-spelling declaration still open at the loop header
that is pruned (unused, uninitialised), extern, register, or one declarator of a multi-declarator span, optionally
twice, (4) a while / do-while / non-constant-trip for loop, plus random extras (if before the loop, a second loop,
a later newer hider, the hider in the for-init, nested blocks). Parent vs new compiler through hunt4.check().
"""
import random
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

argv = sys.argv
sys.argv = ["x", "0", "0", "directed"]
sys.path.insert(0, str(Path(__file__).parent))
import hunt4  # noqa: E402

OLDER = ["struct S %(n)s = { 8 };", "int *%(n)s = &acc;", "int %(n)s[4] = { 1, 2, 3, 4 };",
         "static int %(n)s = 5;", "union U %(n)s = { 3 };", "int %(n)s = 7;", "float %(n)s = 2;",
         "volatile int %(n)s = 4;", "const int %(n)s = 6;", "int %(n)s[n + 1];"]
NEWER = ["int %(n)s;", "extern int %(n)s;", "register int %(n)s;", "int %(n)s, e;", "int %(n)s; int %(n)s;",
         "char %(n)s;", "int *%(n)s;", "struct S %(n)s;", "extern int %(n)s; int e;", "int e, %(n)s;"]
LOOPS = ["while (i < n) { i++; acc += g[i & 3]; }",
         "do { i++; acc += g[i & 3]; } while (i < n);",
         "for (i = 0; i < n; i++) acc += g[i & 3];",
         "while (i < n) { if (acc > 3) acc--; i++; acc += g[i & 3]; }"]
USE = {"struct S": "%(n)s.x", "union U": "%(n)s.q"}


def program(rnd):
    n = rnd.choice(["d", "x1", "obj", "n" * rnd.randrange(20, 40)])
    older = rnd.choice(OLDER) % {"n": n}
    newer = rnd.choice(NEWER) % {"n": n}
    outer = rnd.choice(["char %s" % n, "int %s" % n, "long %s" % n])
    where = rnd.choice(["param", "local"])
    loop = rnd.choice(LOOPS)
    extra_if = "if (acc > 2) acc++; else acc--;" if rnd.random() < 0.4 else ""
    second = rnd.choice(LOOPS) if rnd.random() < 0.4 else ""
    later = ("{ %s }" % (rnd.choice(NEWER) % {"n": n})) if rnd.random() < 0.2 else ""
    inner = "%s\n            i = 0;\n            %s\n            %s\n            %s\n            %s" % (
        newer, extra_if, loop, second.replace("i < n", "i < n + 2"), later)
    if rnd.random() < 0.25:
        inner = "{ %s }" % inner
    head = "int f(int n, %s)" % outer if where == "param" else "int f(int n)"
    decl_outer = "" if where == "param" else "    %s = 1;\n" % outer
    use_older = ""
    for tag, expr in USE.items():
        if older.startswith(tag):
            use_older = "        acc += %s;\n" % (expr % {"n": n})
    return """\
struct S { int x; };
union U { int q; char c; };
int g[8];
int acc;

%s
{
    int i = 0;
%s    {
        %s
        {
            %s
        }
%s    }
    return acc + i + (int)%s;
}

int main(void)
{
    return f(3%s);
}
""" % (head, decl_outer, older, inner, use_older, n, ", 1" if where == "param" else "")


def main():
    count, seed = int(argv[1]), int(argv[2])
    hunt4.WORK.mkdir(parents=True, exist_ok=True)
    srcs = [program(random.Random(seed * 100003 + i)) for i in range(count)]
    bad = leaks = 0
    rcs = {}
    totals = {}
    with ThreadPoolExecutor(max_workers=6) as ex:
        futs = [ex.submit(hunt4.check, i, s, "pruned") for i, s in enumerate(srcs)]
        for f in futs:
            idx, diffs, lk, rc, st = f.result()
            rcs[rc] = rcs.get(rc, 0) + 1
            leaks += lk
            for k, v in st.items():
                totals[k] = totals.get(k, 0) + v
            if diffs:
                bad += 1
                path = hunt4.OUT / ("diff-pruned-%d-%d.c" % (seed, idx))
                path.write_text(srcs[idx])
                print("DIFF", seed, idx, diffs[0][0], diffs[0][1], "->", path)
    print("programs", len(srcs), "diffs", bad, "leaks", leaks, "histogram", rcs)
    print("totals", {k: v for k, v in totals.items() if k.startswith("OM.")})


main()
