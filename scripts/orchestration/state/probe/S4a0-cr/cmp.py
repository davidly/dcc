#!/usr/bin/env python3
"""S2e8a code review: parent dcc vs new dcc over a directory of .c files.

usage: cmp.py DIR [-j N] [--flags default,nonarrow,stackcheck,gline,g] [--noaudit] [--env K=V ...] [--keep]
Each program is compiled by the parent once per flag set and by the new compiler per flag set with
DCC_BIND_AUDIT unset and =1.  Compared: .MAC (from line 2), stdout, stderr (work path normalised), rc.
A `#d<digit>` in anything the new compiler writes is a leak.  Differences are written to DIR/../diffs/<name>.txt.
"""
import argparse
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

NEW = "/home/dave/dcc-wt/s4a0"
OLD = "/home/dave/dcc-wt/s4a0-base"
FLAGS = {"default": [], "nonarrow": ["-fno-narrow"], "stackcheck": ["-fstack-check"], "gline": ["-gline"], "g": ["-g"],
         "module": ["-c"]}
LEAK = re.compile(r"#d[0-9]")


def run(root, src, out, flags, env_extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
    env.update(env_extra)
    if out.exists():
        out.unlink()
    t0 = time.time()
    try:
        p = subprocess.run(["timeout", "-k", "5", "60", root + "/dcc", "-I" + root, str(src), "-o", str(out)] + flags,
                           env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=str(out.parent))
        rc, so, se = p.returncode, p.stdout, p.stderr
    except Exception as e:  # noqa
        rc, so, se = 125, b"", ("EXC %s" % e).encode()
    dt = time.time() - t0
    mac = None
    if out.exists():
        data = out.read_bytes()
        nl = data.find(b"\n")
        mac = data[nl + 1:] if nl >= 0 else b""
    return rc, so, se, mac, dt


def norm(b, wd):
    return b.replace(str(wd).encode(), b"W") if isinstance(b, bytes) else b


def check_one(src, wd, flagsets, audit, extra_env, keep):
    name = src.stem
    diffs = []
    leaks = []
    ncomp = 0
    told = tnew = 0.0
    rcs = []
    for fname in flagsets:
        flags = FLAGS[fname]
        o = run(OLD, src, wd / "o.mac", flags, extra_env)
        ncomp += 1
        told += o[4]
        if fname == flagsets[0]:
            rcs.append(o[0])
        variants = [{}]
        if audit:
            variants.append({"DCC_BIND_AUDIT": "1"})
        for v in variants:
            env = dict(extra_env)
            env.update(v)
            n = run(NEW, src, wd / "n.mac", flags, env)
            ncomp += 1
            tnew += n[4]
            lab = fname + ("+audit" if v else "")
            if v:
                # like for like: the parent also runs with the audit on (a pre-existing audit fatal is not a regression)
                o2 = run(OLD, src, wd / "o2.mac", flags, env)
                ncomp += 1
                told += o2[4]
                on = (o2[0], norm(o2[1], wd), norm(o2[2], wd), o2[3])
            else:
                on = (o[0], norm(o[1], wd), norm(o[2], wd), o[3])
            nn = (n[0], norm(n[1], wd), norm(n[2], wd), n[3])
            if on != nn and v:
                pass
            if on != nn:
                what = []
                if on[0] != nn[0]:
                    what.append("rc %s/%s" % (on[0], nn[0]))
                if on[1] != nn[1]:
                    what.append("stdout")
                if on[2] != nn[2]:
                    what.append("stderr")
                if on[3] != nn[3]:
                    what.append("mac")
                diffs.append((lab, what, on, nn))
            for part, data in (("stdout", n[1]), ("stderr", n[2]), ("mac", n[3] or b"")):
                if LEAK.search(data.decode("latin-1")):
                    leaks.append((lab, part))
    if diffs or leaks:
        dd = wd.parent / "diffs"
        dd.mkdir(exist_ok=True)
        with open(dd / (name + ".txt"), "w") as f:
            for lab, what, on, nn in diffs:
                f.write("== %s %s\n-- parent rc=%s stderr:\n%s\n-- new rc=%s stderr:\n%s\n" % (
                    lab, what, on[0], on[2].decode("latin-1")[:1500], nn[0], nn[2].decode("latin-1")[:1500]))
                if "mac" in what and on[3] is not None and nn[3] is not None:
                    a = on[3].decode("latin-1").split("\n")
                    b = nn[3].decode("latin-1").split("\n")
                    for i in range(min(len(a), len(b))):
                        if a[i] != b[i]:
                            f.write("first mac diff line %d:\n  P: %s\n  N: %s\n" % (i + 2, a[i], b[i]))
                            break
                    else:
                        f.write("mac length differs %d/%d\n" % (len(a), len(b)))
            for lab, part in leaks:
                f.write("LEAK %s %s\n" % (lab, part))
    return name, diffs, leaks, ncomp, told, tnew, rcs[0] if rcs else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("-j", type=int, default=6)
    ap.add_argument("--flags", default="default,nonarrow,stackcheck,gline,g")
    ap.add_argument("--noaudit", action="store_true")
    ap.add_argument("--env", action="append", default=[])
    ap.add_argument("--glob", default="*.c")
    args = ap.parse_args()
    extra = dict(e.split("=", 1) for e in args.env)
    d = Path(args.dir).resolve()
    files = sorted(d.glob(args.glob))
    flagsets = args.flags.split(",")
    wroot = d.parent / "work"
    wroot.mkdir(exist_ok=True)
    nd = nl = nc = nok = ninv = 0
    tslow = []
    told = tnew = 0.0

    def job(args_):
        i, f = args_
        wd = wroot / ("j%d" % (i % args.j))
        wd.mkdir(exist_ok=True)
        # one work dir per worker slot would race: use per-file dir
        wd = wroot / ("w_%s" % f.stem)
        wd.mkdir(exist_ok=True)
        r = check_one(f, wd, flagsets, not args.noaudit, extra, False)
        for x in ("o.mac", "n.mac"):
            try:
                (wd / x).unlink()
            except OSError:
                pass
        try:
            wd.rmdir()
        except OSError:
            pass
        return r

    with ThreadPoolExecutor(args.j) as ex:
        for name, diffs, leaks, ncomp, to, tn, rc in ex.map(job, list(enumerate(files))):
            nc += ncomp
            told += to
            tnew += tn
            if rc == 0:
                nok += 1
            else:
                ninv += 1
            if diffs:
                nd += 1
                print("DIFF %s: %s" % (name, "; ".join("%s %s" % (l, "/".join(w)) for l, w, _, _ in diffs[:4])))
            if leaks:
                nl += 1
                print("LEAK %s: %s" % (name, leaks[:3]))
            if tn > 3 * to + 0.5:
                tslow.append((name, to, tn))
    print("programs=%d (parent rc0=%d, rc!=0=%d) compiles=%d diff_programs=%d leak_programs=%d time old=%.1fs new=%.1fs"
          % (len(files), nok, ninv, nc, nd, nl, told, tnew))
    for s in tslow[:10]:
        print("SLOW %s old=%.2f new=%.2f" % s)


if __name__ == "__main__":
    main()
