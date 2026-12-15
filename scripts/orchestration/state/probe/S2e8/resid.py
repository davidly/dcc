#!/usr/bin/env python3
"""resid.py <root> [files...] : sum DCC_BIND_STATS counters over tests (default tests/*.c) with dcc of <root>.
Prints M1.rewrite.flag_unbound, M1.alias_noted.flag_unbound, S2e8.* and S2c1.* totals. timeout -k 5 60 per compile."""
import os, re, subprocess, sys, glob, concurrent.futures as cf

root = sys.argv[1]
files = sys.argv[2:] or sorted(glob.glob(os.path.join(root, "tests", "*.c")) + glob.glob(os.path.join(root, "tests", "*", "*.c")))
WORK = os.path.expanduser("~/dcc-plan/probe/S2e8/cmpwork")
os.makedirs(WORK, exist_ok=True)


def one(args):
    i, f = args
    env = dict(os.environ, DCC_BIND_STATS="1")
    out = os.path.join(WORK, "r%d-%s.mac" % (i, os.path.basename(root)))
    p = subprocess.run(["timeout", "-k", "5", "60", os.path.join(root, "dcc"), "-I" + root, f, "-o", out],
                       env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    if os.path.exists(out):
        os.unlink(out)
    tot = {}
    for line in p.stderr.decode("latin-1").split("\n"):
        if not line.startswith("; BIND-STATS"):
            continue
        for k, v in re.findall(r"(\S+)=(\d+)", line):
            tot[k] = tot.get(k, 0) + int(v)
    return f, tot


tot = {}
per = {}
with cf.ThreadPoolExecutor(max_workers=int(os.environ.get("JOBS", "6"))) as ex:
    for f, t in ex.map(one, list(enumerate(files))):
        for k, v in t.items():
            tot[k] = tot.get(k, 0) + v
        if t.get("M1.rewrite.flag_unbound"):
            per[f] = t["M1.rewrite.flag_unbound"]
for k in sorted(tot):
    if k.startswith(("S2e8.", "S2c1.bind")) or k in ("M1.rewrite.flag_unbound", "M1.alias_noted.flag_unbound",
                                                    "S2c2.ids", "S2c2.published"):
        print(k, tot[k])
for f, v in sorted(per.items(), key=lambda x: -x[1])[:40]:
    print("  ", v, os.path.relpath(f, root))
