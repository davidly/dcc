#!/usr/bin/env python3
"""p0agg.py [--root DIR] [--per-app] [--match RE] files... : run the instrumented dcc with DCC_BIND_STATS=1
on each file (timeout -k 5 60) and sum the BIND-STATS keys. Prints key=count sorted; --per-app prints per file."""
import os, re, subprocess, sys, collections

root = "/home/dave/dcc-wt/s2e8"
per_app = False
match = r"S2e8\.|flag_unbound|S2c1\.bind"
files = []
args = sys.argv[1:]
while args:
    a = args.pop(0)
    if a == "--root":
        root = args.pop(0)
    elif a == "--per-app":
        per_app = True
    elif a == "--match":
        match = args.pop(0)
    else:
        files.append(a)
rx = re.compile(match)
total = collections.Counter()
out = os.path.expanduser("~/dcc-plan/probe/S2e8/agg.mac")
for f in files:
    env = dict(os.environ, DCC_BIND_STATS="1")
    env.pop("DCC_BIND_AUDIT", None)
    p = subprocess.run(["timeout", "-k", "5", "60", os.path.join(root, "dcc"), "-I" + root, f, "-o", out],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    c = collections.Counter()
    for line in p.stderr.decode(errors="replace").splitlines():
        if not line.startswith("; BIND-STATS") and not line.startswith("BIND-STATS"):
            continue
        for tok in line.split()[2:]:
            if "=" not in tok:
                continue
            k, v = tok.rsplit("=", 1)
            if rx.search(k) and v.isdigit():
                c[k] += int(v)
    total.update(c)
    if per_app:
        print("==", os.path.basename(f))
        for k in sorted(c):
            print("  %s=%d" % (k, c[k]))
if os.path.exists(out):
    os.unlink(out)
print("== TOTAL")
for k in sorted(total):
    print("%s=%d" % (k, total[k]))
