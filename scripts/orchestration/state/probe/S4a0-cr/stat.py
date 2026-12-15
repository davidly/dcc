#!/usr/bin/env python3
"""stat.py DIR J : per program, OM counters of the fixed child (c899e67a) and of the previous head (7f6d0b68)
and the parent; classifies each program where the child stamps fewer merges than the previous head.

For a program: P = parent .MAC, C = child .MAC, V = previous-head .MAC (default flags, audit unset).
  declined_equal : child stamped < prev stamped and C == V == P   (a missed stamp only)
  prev_bug       : V != P (the defect the fix removes), C == P
  child_bad      : C != P
Counts are grouped by the NEW kinds/positions in DIR/man.txt (only programs with exactly the changed-rule effect)."""
import os
import re
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

NEW = "/home/dave/dcc-wt/s4a0"
PREV = "/home/dave/dcc-wt/cr-s4a0-prev"
OLD = "/home/dave/dcc-wt/s4a0-base"
W = "/home/dave/dcc-plan/probe/S4a0-cr/work/stat"
os.makedirs(W, exist_ok=True)
d, jobs = sys.argv[1], int(sys.argv[2])
man = {}
for line in open(os.path.join(d, "man.txt")):
    parts = line.split()
    man[parts[0]] = dict(p.split("=", 1) for p in parts[1:])
files = sorted(f for f in os.listdir(d) if f.endswith(".c"))
ENV = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}


def comp(root, src, out, stats):
    env = dict(ENV)
    if stats:
        env["DCC_BIND_STATS"] = "1"
    p = subprocess.run(["timeout", "-k", "5", "60", root + "/dcc", "-I" + root, src, "-o", out], env=env,
                       capture_output=True)
    mac = None
    if os.path.exists(out):
        mac = open(out, "rb").read().split(b"\n", 1)[1:]
        os.unlink(out)
    err = p.stderr.decode("latin-1")
    c = Counter()
    for k, v in re.findall(r"\b((?:OM|M1\.rewrite_site)\.[A-Za-z0-9_.]*)=(\d+)", err):
        if k.startswith("OM.") or "objmerge" in k:
            c[k] += int(v)
    return p.returncode, mac, c


def job(i_f):
    i, f = i_f
    src = os.path.join(d, f)
    rp, mp, cp = comp(OLD, src, W + "/p%d.mac" % i, False)
    if rp != 0:
        return f, None
    rc, mc, cc = comp(NEW, src, W + "/c%d.mac" % i, True)
    rv, mv, cv = comp(PREV, src, W + "/v%d.mac" % i, True)
    return f, (mp, mc, mv, cc, cv)


res = Counter()
by_kind = Counter()
examples = {}
tsv = open(os.path.join(os.path.dirname(W), "stat_%s.tsv" % os.path.basename(os.path.normpath(d))), "w")
with ThreadPoolExecutor(jobs) as ex:
    for f, r in ex.map(job, list(enumerate(files))):
        if r is None:
            res["parent_rejects"] += 1
            continue
        mp, mc, mv, cc, cv = r
        res["compiled"] += 1
        sc, sv = cc["OM.id_stamped"], cv["OM.id_stamped"]
        tsv.write("%s\t%s\t%s\t%s\t%d\t%d\t%d\t%d\t%d\t%d\n" % (
            f, man[f]["news"], man[f]["older"], man[f]["loop"], sc, sv, int(mv == mp), int(mc == mp),
            cc["OM.hider_ineligible"], cv["OM.hider_ineligible"]))
        m1c = sum(v for k, v in cc.items() if "objmerge" in k)
        m1v = sum(v for k, v in cv.items() if "objmerge" in k)
        if mc != mp:
            res["child_bad"] += 1
            examples.setdefault("child_bad", []).append(f)
        if mv != mp:
            res["prev_bug"] += 1
            examples.setdefault("prev_bug", []).append(f)
        if sc < sv:
            res["declined"] += 1
            res["declined_stamps_lost"] += sv - sc
            if mv == mp:
                res["declined_equal"] += 1
            kinds = man[f]["news"]
            by_kind[kinds] += 1
            examples.setdefault("declined", []).append(f)
        if sc > sv:
            res["child_stamps_more"] += 1
        res["child_stamped"] += sc
        res["prev_stamped"] += sv
        res["child_m1_sites"] += m1c
        res["prev_m1_sites"] += m1v
        if cc["OM.merge"] != cv["OM.merge"]:
            res["merge_count_differs"] += 1
for k in sorted(res):
    print("%-24s %d" % (k, res[k]))
for k, v in examples.items():
    print(k, len(v), v[:6])
# group declines by the first kind@pos token
g = Counter()
for kinds, n in by_kind.items():
    g[kinds.split(",")[0]] += n
print("declined by first NEW:", sorted(g.items(), key=lambda x: -x[1])[:40])
