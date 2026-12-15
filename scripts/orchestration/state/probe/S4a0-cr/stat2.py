#!/usr/bin/env python3
"""stat2.py DIR J : for the programs the child declines to stamp (child stamped < previous head stamped, from
work/stat_<DIR>.tsv), run the previous head (7f6d0b68) with DCC_BIND_AUDIT=1.  rc 0 means the shadow M1 agreed
with the previous head's stamp: such a decline is a pure missed stamp (stage 1 optimisation only);
rc != 0 means the previous stamp contradicted M1 (the fixed defect)."""
import os
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

PREV = "/home/dave/dcc-wt/cr-s4a0-prev"
W = "/home/dave/dcc-plan/probe/S4a0-cr/work/stat2"
os.makedirs(W, exist_ok=True)
d, jobs = sys.argv[1], int(sys.argv[2])
rows = [l.rstrip("\n").split("\t") for l in open("/home/dave/dcc-plan/probe/S4a0-cr/work/stat_%s.tsv" % os.path.basename(os.path.normpath(d)))]
dec = [r for r in rows if int(r[4]) < int(r[5])]
ENV = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
ENV["DCC_BIND_AUDIT"] = "1"


def job(ir):
    i, r = ir
    out = W + "/v%d.mac" % i
    p = subprocess.run(["timeout", "-k", "5", "60", PREV + "/dcc", "-I" + PREV, os.path.join(d, r[0]), "-o", out],
                       env=ENV, capture_output=True)
    if os.path.exists(out):
        os.unlink(out)
    return r, p.returncode, p.stderr.decode("latin-1")


c = Counter()
agree = []
with ThreadPoolExecutor(jobs) as ex:
    for r, rc, err in ex.map(job, list(enumerate(dec))):
        c["declined"] += 1
        if rc == 0:
            c["prev_audit_agrees(pure missed stamp)"] += 1
            agree.append((r[0], r[1], r[2], r[3]))
        else:
            c["prev_audit_fatal(old defect)"] += 1
for k, v in c.items():
    print("%-40s %d" % (k, v))
print("pure missed stamps by NEW kind@pos:")
g = Counter(a[1] for a in agree)
print(sorted(g.items(), key=lambda x: -x[1])[:12])
print("examples", agree[:4])
