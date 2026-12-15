#!/usr/bin/env python3
"""peep.py N SEED J DIR... : compile with parent and child (default, -fno-narrow), run each root's dccpeep
(none, -Os, -Ot, -closed-program) and compare the peepholed output (from line 2)."""
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
N = "/home/dave/dcc-wt/s4a0"
O = "/home/dave/dcc-wt/s4a0-base"
W = "/home/dave/dcc-plan/probe/S4a0-cr/work/peep"
os.makedirs(W, exist_ok=True)
n, seed, jobs = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
files = []
for d in sys.argv[4:]:
    files += [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith(".c")]
random.Random(seed).shuffle(files)
files = files[:n]
ENV = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}


def sh(cmd):
    return subprocess.run(["timeout", "-k", "5", "90"] + cmd, capture_output=True, env=ENV)


def body(path):
    return b"\n".join(l for l in open(path, "rb").read().split(b"\n") if not l.startswith(b"; built with dcc"))


def job(arg):
    i, f = arg
    comps = 0
    diffs = []
    for fl in ([], ["-fno-narrow"]):
        po = sh([O + "/dcc", "-I" + O, f, "-o", W + "/o%d.mac" % i] + fl)
        if po.returncode != 0:
            continue
        pn = sh([N + "/dcc", "-I" + N, f, "-o", W + "/n%d.mac" % i] + fl)
        if pn.returncode != 0:
            diffs.append((f, fl, "child failed"))
            continue
        for pf in ([], ["-Os"], ["-Ot"], ["-closed-program"]):
            ro = sh([O + "/dccpeep"] + pf + [W + "/o%d.mac" % i, W + "/op%d.mac" % i])
            rn = sh([N + "/dccpeep"] + pf + [W + "/n%d.mac" % i, W + "/np%d.mac" % i])
            comps += 1
            if ro.returncode != rn.returncode or body(W + "/op%d.mac" % i) != body(W + "/np%d.mac" % i):
                diffs.append((f, fl, pf))
    for x in ("o", "n", "op", "np"):
        p = W + "/%s%d.mac" % (x, i)
        if os.path.exists(p):
            os.unlink(p)
    return comps, diffs


tot = 0
bad = []
with ThreadPoolExecutor(jobs) as ex:
    for c, d in ex.map(job, list(enumerate(files))):
        tot += c
        bad += d
print("files=%d peep_comparisons=%d diffs=%d" % (len(files), tot, len(bad)))
for b in bad[:5]:
    print(b)
