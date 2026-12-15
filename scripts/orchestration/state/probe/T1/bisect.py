#!/usr/bin/env python3
"""T1 row-8/P1 helper: classify each differing (file, mode) of an rgsplit flip log by cause.

usage: bisect.py RG.diffs OUT.tsv      (T1_FLIP defaults to 1; env T1_FLIP overrides)
For each (file, mode) with a `mac` diff: compile with the parent (t1-base) and the scratch compiler
with T1_FLIP=<n>; then with T1_OFF=* (every find_sym interception off). If the output returns to
the parent, the cause is a reader (the readers hit are listed and each is turned off singly: the
`sole` column lists readers whose single removal restores the parent output). If it does not, the
cause is an in-build node-field/guess bypass (ast_integer_by_form, reverse_pending, base_unresolved ...).
"""
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

T1 = "/home/dave/dcc-wt/t1"
BASE = "/home/dave/dcc-wt/t1-base"
MODES = {"plain": [], "g": ["-g"], "gline": ["-gline"], "stk": ["-fstack-check"],
         "nonarrow": ["-fno-narrow"]}
FLIP = os.environ.get("T1_FLIP", "1")


def comp(root, f, mode, extra_env=None):
    env = dict(os.environ)
    env.pop("T1_OFF", None)
    env.pop("T1_FLIP", None)
    if root == T1:
        env["T1_FLIP"] = FLIP
    env.update(extra_env or {})
    out = "%s/build/w-t1/bis_%d.mac" % (root, os.getpid() * 1000 + abs(hash((f, mode, str(extra_env)))) % 1000)
    r = subprocess.run([root + "/dcc", "-I.", *MODES[mode], f, "-o", out], cwd=root, env=env,
                       capture_output=True, text=True, timeout=300)
    try:
        txt = open(out).read().split("\n", 1)[1]
        os.remove(out)
    except OSError:
        txt = ""
    return txt, r.stderr


def work(item):
    f, mode = item
    parent, _ = comp(BASE, f, mode)
    cur, _ = comp(T1, f, mode)
    if parent == cur:
        return f, mode, "same", "", ""
    off, _ = comp(T1, f, mode, {"T1_OFF": "*"})
    if off != parent:
        # in-build bypasses: switch them off singly and cumulatively
        sites = ["by_form", "lvalue_rev", "reverse", "hook_sym"]
        sole = [s for s in sites if comp(T1, f, mode, {"T1_OFF": "*," + s})[0] == parent]
        allof, _ = comp(T1, f, mode, {"T1_OFF": "*," + ",".join(sites)})
        return f, mode, "build-bypass" if allof == parent else "build-other", ",".join(sole) or "-", ""
    _, err = comp(T1, f, mode, {"DCC_BIND_STATS": "1"})
    readers = sorted(set(re.findall(r"T1\.flip\.reader\.([A-Za-z0-9_]+)=", err)))
    sole = []
    for r in readers:
        o, _ = comp(T1, f, mode, {"T1_OFF": r})
        if o == parent:
            sole.append(r)
    return f, mode, "reader", ",".join(sole) or "-", ",".join(readers)


def main():
    seen = {}
    for line in open(sys.argv[1]):
        m = re.match(r"DIFF (\S+) (\S+) mac", line)
        if m and m.group(1) not in seen:
            seen[m.group(1)] = m.group(2)
    os.makedirs(T1 + "/build/w-t1", exist_ok=True)
    os.makedirs(BASE + "/build/w-t1", exist_ok=True)
    with ThreadPoolExecutor(max_workers=8) as ex:
        res = list(ex.map(work, sorted(seen.items())))
    with open(sys.argv[2], "w") as o:
        o.write("file\tmode\tclass\tsole_readers\tall_readers\n")
        for r in res:
            o.write("\t".join(r) + "\n")
    from collections import Counter
    print(Counter(r[2] for r in res))


main()
