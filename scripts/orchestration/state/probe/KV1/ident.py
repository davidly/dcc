#!/usr/bin/env python3
"""Scratch (KV1): identity-record sweep. For each tests/*.c: dump the MIR, build a D=T table for every function and
site (call 0), recompile with the table and DCC_MIR_KVIEW_REPORT=1; the output must equal the plain compile and no
record may be skipped. Usage: ident.py DCC WORKDIR [JOBS] [LIMIT]"""
import concurrent.futures
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path.home() / "dcc-wt/kv1"
DCC, WORK = Path(sys.argv[1]), Path(sys.argv[2])
JOBS = int(sys.argv[3]) if len(sys.argv) > 3 else 4
LIMIT = int(sys.argv[4]) if len(sys.argv) > 4 else 100000
GEN = ROOT / "scripts" / "kview-gen.py"
HEAD = re.compile(r"^function (\S+) site (\S+) call 0 ", re.M)


def run(source, out, **env):
    full = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
    full.update(env)
    full["ASAN_OPTIONS"] = "detect_leaks=0"
    return subprocess.run([str(DCC), "-I", str(ROOT), str(source), "-o", str(out)], env=full, text=True,
                          capture_output=True, timeout=120, cwd=str(WORK))


def one(source):
    name = source.stem
    mac, dump, table = WORK / (name + ".mac"), WORK / (name + ".dump"), WORK / (name + ".kvt")
    for f in (dump, table):
        f.unlink(missing_ok=True)
    plain = run(source, mac)
    if plain.returncode != 0:
        return name, "skip-rc", 0, 0
    expect = mac.read_text().split("\n", 1)[1]
    run(source, mac, DCC_MIR_KVIEW_DUMP=str(dump))
    if not dump.exists():
        return name, "nodump", 0, 0
    specs = sorted(set("%s:%s" % m for m in HEAD.findall(dump.read_text())))
    if not specs:
        return name, "nospecs", 0, 0
    gen = subprocess.run(["python3", str(GEN), "--table", str(table), "--parent", str(dump), "--typed", str(dump),
                          *specs], text=True, capture_output=True)
    if gen.returncode != 0:
        return name, "gen-fail: " + gen.stderr.strip()[:100], 0, 0
    done = run(source, mac, DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1")
    got = mac.read_text().split("\n", 1)[1] if mac.exists() else ""
    fired = len(re.findall(r"^kview: fired", done.stderr, re.M))
    skipped = len(re.findall(r"^kview: skipped", done.stderr, re.M))
    if done.returncode != 0:
        return name, "RC=%d %s" % (done.returncode, done.stderr.strip()[-200:]), fired, skipped
    if got != expect:
        return name, "OUTPUT DIFFERS", fired, skipped
    for f in (dump, table, mac):
        f.unlink(missing_ok=True)
    return name, "ok" if not skipped else "SKIPPED", fired, skipped


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    files = sorted(p for p in (ROOT / "tests").glob("*.c") if p.stat().st_size < 40000)[:LIMIT]
    total_fired = total_skipped = 0
    bad = []
    tally = {}
    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        for name, status, fired, skipped in pool.map(one, files):
            total_fired += fired
            total_skipped += skipped
            key = status.split(":")[0].split(" ")[0]
            tally[key] = tally.get(key, 0) + 1
            if status not in ("ok", "skip-rc", "nospecs") and not status.startswith("gen-fail"):
                bad.append((name, status))
    print("files", len(files), "fired", total_fired, "skipped", total_skipped, "tally", tally)
    for name, status in bad[:20]:
        print("BAD", name, status)
    return 1 if bad else 0


sys.exit(main())
