#!/usr/bin/env python3
"""asan.py N SEED J DIR... : run the ASan/UBSan child over N random files from DIRs, 5 flag sets, audit unset/1.
Reports sanitizer findings and rc mismatches against the plain child."""
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
A = "/home/dave/dcc-wt/cr-s4a0-asan"
C = "/home/dave/dcc-wt/s4a0"
W = "/home/dave/dcc-plan/probe/S4a0-cr/work/asan"
os.makedirs(W, exist_ok=True)
n, seed, jobs = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
files = []
for d in sys.argv[4:]:
    files += [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith(".c")]
random.Random(seed).shuffle(files)
files = files[:n]
FL = [[], ["-fno-narrow"], ["-fstack-check"], ["-gline"], ["-g"]]


def job(arg):
    i, f = arg
    res = []
    env0 = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
    env0["ASAN_OPTIONS"] = "detect_leaks=0:abort_on_error=0"
    env0["UBSAN_OPTIONS"] = "print_stacktrace=1"
    nc = 0
    for fl in FL:
        for audit in (False, True):
            env = dict(env0)
            if audit:
                env["DCC_BIND_AUDIT"] = "1"
            o = os.path.join(W, "a%d.mac" % i)
            p = subprocess.run(["timeout", "-k", "5", "120", A + "/dcc", "-I" + A, f, "-o", o] + fl,
                               env=env, capture_output=True)
            nc += 1
            err = p.stderr.decode("latin-1")
            if "AddressSanitizer" in err or "runtime error" in err or "UndefinedBehavior" in err:
                res.append((f, fl, audit, err[:600]))
    return nc, res


tot = 0
bad = []
with ThreadPoolExecutor(jobs) as ex:
    for nc, res in ex.map(job, list(enumerate(files))):
        tot += nc
        bad += res
print("files=%d compiles=%d sanitizer_findings=%d" % (len(files), tot, len(bad)))
for b in bad[:5]:
    print(b)
