#!/usr/bin/env python3
"""g4cmp.py files... : compare the AST fields (DCC_AST_DUMP: type, sym, hides_enum, hidden_sym, deferred_types) and the
canonical pre-id MIR (G4_PREID, #d<n> -> #d) of the instrumented parent (s2e8-g4p) and current (s2e8-g4c) trees.
Prints DIFF <file> <mode> per difference. timeout -k 5 60 per compile."""
import os, subprocess, sys, concurrent.futures as cf

TREES = (("p", "/home/dave/dcc-wt/s2e8-g4p"), ("c", "/home/dave/dcc-wt/s2e8-g4c"))
MODES = {"plain": [], "nonarrow": ["-fno-narrow"]}
WORK = os.path.expanduser("~/dcc-plan/probe/S2e8/cmpwork")


def line_ok(x, y):
    if x == y:
        return True
    if x.startswith(b"PREID") and y.startswith(b"PREID"):
        xs = x.rsplit(b" nm=", 1)
        ys = y.rsplit(b" nm=", 1)
        if len(xs) == 2 and len(ys) == 2 and xs[0] == ys[0]:
            xn, _, xb = xs[1].partition(b" bn=")
            yn, _, yb = ys[1].partition(b" bn=")
            ok_n = xn == yn or (yn.startswith(b"#d") and not xn.startswith(b"#"))
            ok_b = xb == yb or (yb.startswith(b"#d") and not xb.startswith(b"#"))
            return ok_n and ok_b
    return False


def norm_pair(pe, ce):
    """Lines pairwise: where the current insn names a declaration by id (nm=#d) and the parent by its source spelling,
    mask the name on both; everything else must be equal."""
    a = pe.split(b"\n")
    b = ce.split(b"\n")
    return len(a) == len(b) and all(line_ok(x, y) for x, y in zip(a, b))


def one(a):
    path, mode, idx = a
    env = dict(os.environ, G4_PREID="1", DCC_AST_DUMP="1")
    env.pop("DCC_BIND_STATS", None)
    res = []
    for who, root in TREES:
        out = os.path.join(WORK, "g4-%d-%s-%s.mac" % (idx, mode, who))
        p = subprocess.run(["timeout", "-k", "5", "60", os.path.join(root, "dcc"), "-I" + root, *MODES[mode], path, "-o", out],
                           env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if os.path.exists(out):
            os.unlink(out)
        err = p.stderr.replace(path.encode(), b"F")
        res.append((p.returncode, err))
    return path, mode, res[0][0] == res[1][0] and norm_pair(res[0][1], res[1][1]), res


def main():
    os.makedirs(WORK, exist_ok=True)
    files = [os.path.abspath(f) for f in sys.argv[1:]]
    jobs = [(f, m, i) for i, f in enumerate(files) for m in MODES]
    bad = 0
    with cf.ThreadPoolExecutor(max_workers=int(os.environ.get("JOBS", "6"))) as ex:
        for path, mode, same, res in ex.map(one, jobs):
            if not same:
                bad += 1
                print("DIFF", path, mode)
                if os.environ.get("SHOW"):
                    a = res[0][1].split(b"\n")
                    b = res[1][1].split(b"\n")
                    if len(a) != len(b):
                        print("  LEN", len(a), len(b))
                    for x, y in zip(a, b):
                        if not line_ok(x, y):
                            print("  P:", x.decode("latin-1"))
                            print("  C:", y.decode("latin-1"))
                            break
    print("files", len(files), "jobs", len(jobs), "diffs", bad)


main()
