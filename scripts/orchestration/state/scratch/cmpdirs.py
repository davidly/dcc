#!/usr/bin/env python3
"""cmpdirs.py dir...: new vs base dcc, raw .mac, modes x audit; prints files with a difference."""
import concurrent.futures as cf
import glob
import os
import subprocess
import sys

NEW = "/home/dave/dcc-wt/s2e3/dcc"
BASE = "/home/dave/dcc-wt/s2e3-base/dcc"
WORK = "/home/dave/dcc-plan/probe/S2e3/cr/work"
MODES = ["", "-g", "-fno-narrow"]


def run(cmd, path, mode, audit, out):
    env = dict(os.environ)
    env.pop("DCC_BIND_AUDIT", None)
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    if os.path.exists(out):
        os.unlink(out)
    p = subprocess.run([cmd, path, "-S", "-o", out] + ([mode] if mode else []),
                       env=env, capture_output=True, text=True, timeout=120)
    mac = open(out, "rb").read().split(b"\n", 1)[-1] if os.path.exists(out) else None
    return p.returncode, mac, p.stderr.replace(path, "F")


def one(path):
    tag = os.path.basename(path)
    bad = []
    for m in MODES:
        ref = run(BASE, path, m, False, os.path.join(WORK, tag + ".b"))
        for audit in (False, True):
            got = run(NEW, path, m, audit, os.path.join(WORK, tag + ".n%d" % audit))
            if got != ref:
                bad.append("%s%s" % (m or "plain", "+audit" if audit else ""))
    return path, bad


def main():
    os.makedirs(WORK, exist_ok=True)
    files = []
    for d in sys.argv[1:]:
        files += sorted(glob.glob(os.path.join(d, "*.c")))
    n = 0
    with cf.ThreadPoolExecutor(8) as ex:
        for path, bad in ex.map(one, files):
            n += 1
            if bad:
                print("DIFF", path, ",".join(bad))
    print("cmpdirs: %d files" % n)


main()
