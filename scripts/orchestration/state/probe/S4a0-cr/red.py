#!/usr/bin/env python3
"""Line-level ddmin reducer: red.py IN.c OUT.c [audit]
Keeps a candidate if parent rc==0 and (child rc != parent rc, or MAC from line 2 differs)."""
import subprocess, sys, os, tempfile
NEW = "/home/dave/dcc-wt/s4a0"
OLD = "/home/dave/dcc-wt/s4a0-base"
W = "/home/dave/dcc-plan/probe/S4a0-cr/work/red"
os.makedirs(W, exist_ok=True)
FLAGS = sys.argv[4].split(",") if len(sys.argv) > 4 else []


def run(root, src, audit):
    env = dict(os.environ)
    env.pop("DCC_BIND_AUDIT", None)
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    out = os.path.join(W, "o.mac")
    if os.path.exists(out):
        os.unlink(out)
    p = subprocess.run(["timeout", "-k", "5", "30", root + "/dcc", "-I" + root] + FLAGS + [src, "-o", out],
                       capture_output=True, env=env)
    mac = b""
    if os.path.exists(out):
        mac = open(out, "rb").read().split(b"\n", 1)[-1]
    return p.returncode, mac, p.stderr


def interesting(lines):
    src = os.path.join(W, "c.c")
    open(src, "w").write("".join(lines))
    audit = len(sys.argv) > 3 and sys.argv[3] == "audit"
    po = run(OLD, src, False)
    if po[0] != 0:
        return False
    pn = run(NEW, src, audit)
    if audit:
        return pn[0] != 0 and b"fatal" in pn[2]
    return pn[0] != po[0] or pn[1] != po[1]


def main():
    lines = open(sys.argv[1]).read().splitlines(True)
    assert interesting(lines), "not interesting at start"
    n = 2
    while len(lines) >= 2:
        chunk = max(1, len(lines) // n)
        changed = False
        i = 0
        while i < len(lines):
            cand = lines[:i] + lines[i + chunk:]
            if cand and interesting(cand):
                lines = cand
                changed = True
            else:
                i += chunk
        if not changed:
            if chunk == 1:
                break
            n = min(len(lines), n * 2)
        else:
            n = max(n - 1, 2)
    open(sys.argv[2], "w").write("".join(lines))
    print("reduced to", len(lines), "lines")


main()
