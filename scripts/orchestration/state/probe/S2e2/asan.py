#!/usr/bin/env python3
"""Compile the S2e2 focus set with the ASan/UBSan dcc (audit on/off, three flag sets)."""
import glob
import os
import random
import subprocess
import sys
from pathlib import Path

sys.argv = ["x", "0"]
src = open("/home/dave/dcc-plan/probe/S2e2/sizesweep.py").read().replace("\nmain()\n", "\n")
exec(compile(src, "sizesweep", "exec"))

REPO = "/home/dave/dcc-wt/s2e2"
ASAN = REPO + "/build/ctest-asan/bin/dcc"
OUT = REPO + "/build/asan-out.mac"
files = sorted(glob.glob(REPO + "/tests/tblk*.c")) + [
    REPO + "/tests/" + n + ".c" for n in
    ("tc89decl", "tszblock", "tszderiv", "tfuzzclo", "tfuzzcl3", "tmirfix", "tforsco", "tcapblk", "tc99ctl", "tpowwide")]
for s in range(7000, 7150):
    p = WORK / ("as%d.c" % s)
    p.write_text(SGen(random.Random(s)).program())
    files.append(str(p))
bad = compiles = 0
for f in files:
    if not os.path.exists(f):
        continue
    for flags in ((), ("-g",), ("-fno-narrow",)):
        for audit in (0, 1):
            env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")
            env.pop("DCC_BIND_AUDIT", None)
            if audit:
                env["DCC_BIND_AUDIT"] = "1"
            p = subprocess.run([ASAN, f, "-S", "-o", OUT, *flags], cwd=REPO, env=env, text=True,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            compiles += 1
            if "ERROR: AddressSanitizer" in p.stderr or "runtime error" in p.stderr:
                bad += 1
                print("SANITIZER", f, flags, audit, p.stderr[:300])
print("asan compiles=%d bad=%d" % (compiles, bad))
for f in glob.glob(str(WORK / "as*.c")):
    os.unlink(f)
