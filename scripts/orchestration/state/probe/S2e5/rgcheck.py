#!/usr/bin/env python3
"""Local RG companion: for each tests/*.c, tests/diagnostics/*.c, tests/mir-clobber/*.c compile with the new compiler
(plain, and again with DCC_BIND_AUDIT=1) and report rc histogram, rc 124/137, slow compiles and rc==0 without output."""
import os
import subprocess
import sys
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

REPO = Path("/home/dave/dcc-wt/s2e5")
NEW = REPO / "dcc"
OUT = Path("/home/dave/dcc-plan/probe/S2e5/rgcheck-out")
OUT.mkdir(exist_ok=True)
files = []
for d in ("tests", "tests/diagnostics", "tests/mir-clobber"):
    files += sorted(str(Path(d) / n) for n in os.listdir(REPO / d) if n.endswith(".c"))


def one(item):
    i, f, audit = item
    env = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT",)}
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    out = OUT / ("%d.mac" % i)
    if out.exists():
        out.unlink()
    t0 = time.time()
    p = subprocess.run([str(NEW), "-I.", f, "-o", str(out)], cwd=REPO, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, timeout=130)
    ms = int((time.time() - t0) * 1000)
    ok = out.exists()
    if out.exists():
        out.unlink()
    return f, audit, p.returncode, ms, ok


items = [(i, f, a) for a in (False, True) for i, f in enumerate(files)]
with ThreadPoolExecutor(8) as ex:
    res = list(ex.map(one, items))
hist = Counter((a, rc) for f, a, rc, ms, ok in res)
print("files", len(files), "compiles", len(res))
print("rc histogram (audit, rc):", dict(hist))
print("rc 124/137:", [r for r in res if r[2] in (124, 137)])
print("TIME >= 119000:", [r for r in res if r[3] >= 119000])
print("rc 0 without output:", [r for r in res if r[2] == 0 and not r[4]])
print("max ms:", max(r[3] for r in res))
