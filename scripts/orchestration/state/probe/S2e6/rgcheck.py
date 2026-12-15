#!/usr/bin/env python3
"""rgcheck.py: local raw-output regression between a PARENT and a CURRENT dcc tree.

For every file x mode x audit setting, compile with BOTH compilers and compare the .MAC (minus the version line; debug
data of -g/-gline lives inside it), stdout, stderr and rc. FAIL on rc 124/137, TIME >= 119000 ms, a missing .MAC when
rc == 0, or any difference. Invalid inputs are compared the same way (diagnostic text + line, same rc). The `#d`
oracle counts `#d<digits>` in the CURRENT compiler's .MAC, stdout and stderr (must be 0).

  rgcheck.py --cur /home/dave/dcc-wt/s2e6 --parent /home/dave/dcc-wt/s2e6-base [--modes plain,g,gline,stk,nonarrow]
             [--audit 0|1|both] [--reports] [--peep] [--dirs tests,tests/diagnostics,tests/mir-clobber]
             [--list list.txt | f.c ...] [--jobs 8] [--stats]

--reports sets the DCC_MIR_*_REPORT family (they print/hash instruction names); --peep also runs dccpeep -Ot on both
.MAC files and compares them; --stats also exports DCC_BIND_STATS=1 to the current compiler only (the
`; BIND-STATS` stderr lines are stripped before the comparison).
"""
import argparse
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from collections import Counter
from pathlib import Path

MODES = {"plain": [], "g": ["-g"], "gline": ["-gline"], "stk": ["-fstack-check"], "nonarrow": ["-fno-narrow"]}
REPORT_ENV = ["DCC_MIR_REPORT", "DCC_MIR_MACHINE_REPORT", "DCC_MIR_OBJECT_REPORT", "DCC_MIR_SLOT_REPORT",
              "DCC_MIR_SELECT_REPORT", "DCC_MIR_COST_REPORT", "DCC_MIR_HOMED_REPORT", "DCC_MIR_POINTER_REPORT",
              "DCC_MIR_SCHEDULE_REPORT", "DCC_MIR_CSE_REPORT", "DCC_MIR_ALLOCATION_REPORT"]
LEAK = re.compile(rb"#d[0-9]")
SCRUB = ("DCC_BIND_AUDIT", "DCC_BIND_STATS")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cur", required=True)
    ap.add_argument("--parent", required=True)
    ap.add_argument("--modes", default="plain,g,gline,stk,nonarrow")
    ap.add_argument("--audit", default="both", choices=("0", "1", "both"))
    ap.add_argument("--reports", action="store_true")
    ap.add_argument("--peep", action="store_true")
    ap.add_argument("--stats", action="store_true")
    ap.add_argument("--dirs", default="tests,tests/diagnostics,tests/mir-clobber")
    ap.add_argument("--list")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("files", nargs="*")
    args = ap.parse_args()

    cur = Path(args.cur)
    parent = Path(args.parent)
    modes = args.modes.split(",")
    audits = {"0": (0,), "1": (1,), "both": (0, 1)}[args.audit]
    files = list(args.files)
    if args.list:
        files += [l.strip() for l in open(args.list) if l.strip()]
    if not files:
        for d in args.dirs.split(","):
            files += sorted(d + "/" + n for n in os.listdir(cur / d) if n.endswith(".c"))
    work = Path(os.path.expanduser("~/dcc-plan/probe/S2e6/rgwork"))
    work.mkdir(parents=True, exist_ok=True)

    def compile_one(root, f, mode, audit, tag, is_cur):
        env = {k: v for k, v in os.environ.items() if k not in SCRUB}
        if audit:
            env["DCC_BIND_AUDIT"] = "1"
        if args.stats and is_cur:
            env["DCC_BIND_STATS"] = "1"
        if args.reports:
            for k in REPORT_ENV:
                env[k] = "1"
        out = work / (tag + ".mac")
        if out.exists():
            out.unlink()
        t0 = time.time()
        try:
            p = subprocess.run([str(root / "dcc"), "-I.", *MODES[mode], f, "-o", str(out)], cwd=root, env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=130)
            rc, so, se = p.returncode, p.stdout, p.stderr
        except subprocess.TimeoutExpired:
            rc, so, se = 124, b"", b""
        ms = int((time.time() - t0) * 1000)
        mac = None
        if out.exists():
            mac = out.read_bytes().split(b"\n", 1)[-1]
        peep = None
        if args.peep and mac is not None:
            pout = work / (tag + ".peep")
            q = subprocess.run([str(root / "dccpeep"), "-Ot", str(out), str(pout)], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
            peep = (q.returncode, b"\n".join(l for l in pout.read_bytes().split(b"\n")
                                             if not l.startswith(b"; built with dcc")) if pout.exists() else None)
            if pout.exists():
                pout.unlink()
        if out.exists():
            out.unlink()
        se = b"\n".join(l for l in se.split(b"\n") if not l.startswith(b"; BIND-STATS"))
        return rc, so, se, mac, ms, peep

    def one(item):
        i, f, mode, audit = item
        tag = "%d-%s-%d" % (i, mode, audit)
        res = []
        with ThreadPoolExecutor(2) as ex:
            fp = ex.submit(compile_one, parent, f, mode, audit, tag + "p", False)
            fc = ex.submit(compile_one, cur, f, mode, audit, tag + "c", True)
            p, c = fp.result(), fc.result()
        # the parent runs from its own root: normalise nothing else, paths are relative (-I. and a tests/ path)
        if p[0] != c[0]:
            res.append("rc")
        if p[1] != c[1]:
            res.append("out")
        if p[2] != c[2]:
            res.append("err")
        if p[3] != c[3]:
            res.append("mac")
        if p[5] != c[5]:
            res.append("peep")
        bad = []
        if c[0] in (124, 137) or p[0] in (124, 137):
            bad.append("RC124/137")
        if max(c[4], p[4]) >= 119000:
            bad.append("TIME")
        if c[0] == 0 and c[3] is None:
            bad.append("NOMAC")
        leaks = sum(len(LEAK.findall(x)) for x in (c[1], c[2], c[3] or b""))
        if leaks:
            bad.append("LEAK%d" % leaks)
        return f, mode, audit, res, bad, c[0], max(c[4], p[4])

    items = [(i, f, m, a) for i, f in enumerate(files) for m in modes for a in audits]
    with ThreadPoolExecutor(args.jobs) as ex:
        results = list(ex.map(one, items))
    diffs = [r for r in results if r[3]]
    bads = [r for r in results if r[4]]
    for f, mode, audit, res, bad, rc, ms in diffs:
        print("DIFF", f, mode, "audit=%d" % audit, ",".join(res))
    for f, mode, audit, res, bad, rc, ms in bads:
        print("FAIL", f, mode, "audit=%d" % audit, ",".join(bad), "rc=%d" % rc, "ms=%d" % ms)
    hist = Counter((a, rc) for f, m, a, res, bad, rc, ms in results)
    print("files", len(files), "compiles(pairs)", len(results), "rc histogram (audit, rc):", dict(hist))
    print("max ms:", max(r[6] for r in results) if results else 0)
    print("RGCHECK", "FAIL" if (diffs or bads) else "PASS", "diffs=%d fails=%d" % (len(diffs), len(bads)))
    return 1 if (diffs or bads) else 0


if __name__ == "__main__":
    sys.exit(main())
