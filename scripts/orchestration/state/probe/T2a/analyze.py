#!/usr/bin/env python3
"""Classify the functions where the parent's output differs from the model (reads m/ from matrix.py)."""
import collections
import os
import subprocess
import sys

KEYS = ["pa", "gl", "sm", "ar", "pt", "st", "rg", "gp", "sa"]
CN = ["c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8", "c9", "ca", "cb", "cc", "cd", "ce", "cf"]
LT = ["char", "unsigned char", "short", "unsigned short", "int", "unsigned"]
out = sys.argv[1]
mode = sys.argv[2] if len(sys.argv) > 2 else "peep"
tags = collections.Counter()
total_bad = {"A": 0, "B": 0}
for name in sorted(os.listdir(out)):
    if not name.endswith(".exp"):
        continue
    name = name[:-4]
    exp = open(os.path.join(out, name + ".exp")).read().split("\n")
    exp = [x for x in exp if x]
    li = int(name[1])
    for tag in "AB":
        com = os.path.join(out, "b", name, mode + tag, "T.COM")
        r = subprocess.run(["/home/dave/GitHub/ntvcm/ntvcm", "-s:0", com], stdout=subprocess.PIPE, timeout=600)
        got = [x for x in r.stdout.decode(errors="replace").replace("\r", "").split("\n") if x.strip()]
        for g, e in zip(got, exp):
            if g != e:
                n = int(e.split()[0])
                total_bad[tag] += 1
                if tag == "A":
                    key = KEYS[n // 120]
                    rem = n % 120
                    ck = CN[rem // 8]
                    off = rem % 8
                    ct = "long" if off < 4 else "ulong"
                    op = "<<=" if (off % 4) < 2 else ">>="
                    used = off % 2
                    tags[(LT[li], key, ck, ct, op, used)] += 1
print("bad functions parent=%d fixed=%d" % (total_bad["A"], total_bad["B"]))
by = collections.Counter()
for k, v in tags.items():
    by[(k[0], k[1], k[4], k[5])] += 1
for k in sorted(by):
    print(k, by[k])
print("count kinds:", sorted(set(k[2] for k in tags)))
print("ct kinds:", sorted(set(k[3] for k in tags)))
