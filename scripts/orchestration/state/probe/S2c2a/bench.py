#!/usr/bin/env python3
"""A/B compile-time bench: bench.py <repo> <cmpA> <cmpB> [reps]. Interleaves A,B,A,B... and prints medians.
Sets: corpus (tests/*.c, plain, 8 parallel), tblk (tests/tblk*.c plain, sequential), tcapblk -gline, mm.c."""
import glob, os, statistics, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

repo, A, B = sys.argv[1], sys.argv[2], sys.argv[3]
reps = int(sys.argv[4]) if len(sys.argv) > 4 else 3
os.chdir(repo)
out = os.path.join(repo, "build", "bench-s2c2a")
os.makedirs(out, exist_ok=True)


def run(c, f, opts):
    n = f.replace("/", "_")
    subprocess.run([c, "-I.", *opts, f, "-o", os.path.join(out, n + ".mac")],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=300)


def timed(fn):
    t0 = time.time()
    c0 = os.times()
    fn()
    c1 = os.times()
    return time.time() - t0, (c1.children_user - c0.children_user) + (c1.children_system - c0.children_system)


corpus = sorted(glob.glob("tests/*.c"))
tblk = sorted(glob.glob("tests/tblk*.c"))
sets = {
    "corpus": lambda c: list(ThreadPoolExecutor(8).map(lambda f: run(c, f, []), corpus)),
    "tblk": lambda c: [run(c, f, []) for f in tblk],
    "tcapblk-gline": lambda c: run(c, "tests/tcapblk.c", ["-gline"]),
    "mm.c": lambda c: run(c, "tests/mm.c", []),
}
res = {(s, c): [] for s in sets for c in (A, B)}
for _ in range(reps):
    for s, fn in sets.items():
        for c in (A, B):
            res[(s, c)].append(timed(lambda: fn(c)))
for s in sets:
    wa = statistics.median(w for w, _ in res[(s, A)])
    wb = statistics.median(w for w, _ in res[(s, B)])
    ca = statistics.median(x for _, x in res[(s, A)])
    cb = statistics.median(x for _, x in res[(s, B)])
    print("%-14s wall A=%.3f B=%.3f (%+.2f%%)  cpu A=%.3f B=%.3f (%+.2f%%)" %
          (s, wa, wb, 100 * (wb - wa) / wa, ca, cb, 100 * (cb - ca) / ca))
    print("   wall runs A=%s B=%s" % ([round(w, 2) for w, _ in res[(s, A)]], [round(w, 2) for w, _ in res[(s, B)]]))
