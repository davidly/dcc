#!/usr/bin/env python3
import os
import subprocess
import sys
import random
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, "/home/dave/dcc-wt/s2e5")
from scripts.tests import test_bind_id as t

ASAN = "/home/dave/dcc-plan/probe/S2e5/dcc-new-asan"
REPO = Path("/home/dave/dcc-wt/s2e5")
WORK = Path("/home/dave/dcc-plan/probe/S2e5/asan-work")
WORK.mkdir(exist_ok=True)
jobs = []
for n in ("tvolopt", "tforsco", "tfshome", "tfzeroc", "tblkshd", "tblkhide", "tblkbind", "tblkstor", "tfconv",
          "tboolopt", "tsjvol", "tsjdeep", "tmirfix", "tfdivr", "tpowwide", "tc89decl", "ptrig", "tclitini"):
    p = REPO / "tests" / (n + ".c")
    if p.exists():
        jobs.append((n, p.read_text()))
for name, src in t.VCF_PROGRAMS + t.VCF_INVALID:
    jobs.append(("vcf_" + name, src))
srcs = open("/home/dave/dcc-plan/probe/S2e5/hunt.py").read().replace("\nmain()\n", "\n")
ns = {}
exec(compile(srcs, "hunt", "exec"), ns)
for i, s in enumerate(ns["DIRECTED"]):
    jobs.append(("dir%d" % i, s))
for i in range(60):
    jobs.append(("gen%d" % i, ns["Gen"](random.Random(900 + i), False).program()))


def one(item):
    idx, (name, src) = item
    bad = []
    wd = WORK / str(idx)
    wd.mkdir(exist_ok=True)
    (wd / "t.c").write_text(src)
    for flags in ([], ["-g"], ["-fno-narrow"]):
        env = dict(os.environ, DCC_BIND_AUDIT="1", ASAN_OPTIONS="detect_leaks=0", UBSAN_OPTIONS="print_stacktrace=1")
        try:
            p = subprocess.run([ASAN, "-I.", str(wd / "t.c"), "-o", str(wd / "t.mac")] + flags, cwd=REPO, env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=600)
        except subprocess.TimeoutExpired:
            bad.append((name, flags, "timeout"))
            continue
        if "runtime error" in p.stderr or "AddressSanitizer" in p.stderr or "internal error" in p.stderr or p.returncode not in (0, 1):
            bad.append((name, flags, p.returncode, p.stderr[:600]))
    return bad


with ThreadPoolExecutor(8) as ex:
    res = list(ex.map(one, enumerate(jobs)))
bad = [b for r in res for b in r]
print("sources", len(jobs), "compiles", len(jobs) * 3, "sanitizer/internal problems", len(bad))
for b in bad[:10]:
    print(b)
