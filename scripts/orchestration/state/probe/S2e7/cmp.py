#!/usr/bin/env python3
"""cmp.py [--audit] [--stats] files...  : compare parent (s2e6-base) and current dcc on each file in 5 modes.
Prints DIFF <file> <mode> <what> per difference, then a summary. Output (mac minus line 1, stdout, stderr, rc).
--stats runs only the CURRENT compiler with DCC_BIND_STATS=1 (stats counters must not change output either)."""
import os, subprocess, sys, concurrent.futures as cf

PARENT = "/home/dave/dcc-wt/s2e7-base/dcc"
CUR = "/home/dave/dcc-wt/s2e7/dcc"
PROOT = "/home/dave/dcc-wt/s2e7-base"
CROOT = "/home/dave/dcc-wt/s2e7"
MODES = {"plain": [], "g": ["-g"], "gline": ["-gline"], "stk": ["-fstack-check"], "nonarrow": ["-fno-narrow"]}
WORK = os.path.expanduser("~/dcc-plan/probe/S2e7/cmpwork")


def run(comp, root, path, flags, env, tag):
    out = os.path.join(WORK, tag + ".mac")
    p = subprocess.run([comp, "-I" + root, *flags, path, "-o", out], env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
    mac = b""
    if os.path.exists(out):
        mac = open(out, "rb").read().split(b"\n", 1)[-1]
        os.unlink(out)
    err = p.stderr.replace(path.encode(), b"F")
    err = b"\n".join(l for l in err.split(b"\n") if not l.startswith(b"; BIND-STATS"))
    return p.returncode, p.stdout, err, mac


def one(args):
    path, mode, audit, stats, idx = args
    env = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS")}
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    r = []
    for who, comp, root in (("p", PARENT, PROOT), ("c", CUR, CROOT)):
        e = dict(env)
        if stats and who == "c":
            e["DCC_BIND_STATS"] = "1"
        try:
            r.append(run(comp, root, path, MODES[mode], e, "%d-%s-%s" % (idx, mode, who)))
        except subprocess.TimeoutExpired:
            r.append((124, b"", b"timeout", b""))
    diffs = [n for n, a, b in zip(("rc", "out", "err", "mac"), r[0], r[1]) if a != b]
    return path, mode, diffs, r[0][0], r[1][0], r[1][2]


def main():
    os.makedirs(WORK, exist_ok=True)
    audit = "--audit" in sys.argv
    stats = "--stats" in sys.argv
    files = [a for a in sys.argv[1:] if not a.startswith("--")]
    jobs = []
    for i, f in enumerate(files):
        for m in MODES:
            jobs.append((os.path.abspath(f), m, audit, stats, i))
    bad = 0
    st = {}
    with cf.ThreadPoolExecutor(max_workers=int(os.environ.get("JOBS", "8"))) as ex:
        for path, mode, diffs, rcp, rcc, err in ex.map(one, jobs):
            st[(rcp, rcc)] = st.get((rcp, rcc), 0) + 1
            if diffs:
                bad += 1
                print("DIFF", path, mode, ",".join(diffs))
            if b"internal error" in err or b"bind audit" in err or rcc in (124, 137):
                bad += 1
                print("BAD", path, mode, rcc, err[:200])
    print("files", len(files), "compiles", len(jobs), "diffs/bad", bad, "rc pairs", st)
    sys.exit(1 if bad else 0)


main()
