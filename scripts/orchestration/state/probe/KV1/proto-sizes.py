#!/usr/bin/env python3
"""Scratch (KV1): do the S3p7e prototype records need more than T? Reads the k7 dumps, prints D vs T per file."""
import re
import sys
from pathlib import Path

ROOT = Path.home() / "dcc-plan/probe/S3p7e"
I = re.compile(r"^;K7I (\d+) (\S+) (.*)$")
E = re.compile(r"^;K7E (.*)$")
KV = re.compile(r"(\w+)=(\S*)")


def parse(path):
    calls, cur = [], None
    for line in Path(path).read_text(errors="replace").splitlines():
        m = E.match(line)
        if m:
            cur = {"h": dict(KV.findall(m.group(1))), "i": []}
            calls.append(cur)
            continue
        m = I.match(line)
        if m and cur is not None:
            f = dict(KV.findall(m.group(3)))
            cur["i"].append((m.group(2), int(f["lb"]), f["d"], f["s"]))
    return calls


def bound(insns):
    b = 0
    for op, lb, _, _ in insns:
        if op in ("label", "jump", "brfalse") and lb >= b:
            b = lb + 1
    return b


def maxval(insns):
    m = -1
    for _, _, d, s in insns:
        for v in [d] + s.split(","):
            m = max(m, int(v))
    return m


ops = set()
worst = 0
for cfg in ("plain", "perf", "c"):
    for p in sorted((ROOT / ("vp-" + cfg)).glob("*.k7")):
        f = ROOT / ("vf-" + cfg) / p.name
        if not f.exists():
            continue
        P, F = parse(p), parse(f)
        for c in range(min(len(P), len(F), 2)):
            if c == 1 and p.name != "catalan-main.k7":
                continue
            D, T = P[c], F[c]
            for op, *_ in D["i"] + T["i"]:
                ops.add(op)
            dc, tc = len(D["i"]), len(T["i"])
            dnv, tnv = int(D["h"]["nv"]), int(T["h"]["nv"])
            dlb, tnl = bound(D["i"]), int(T["h"]["nl"])
            dmax, tmax = maxval(D["i"]), maxval(T["i"])
            flag = []
            if dc > tc:
                flag.append("COUNT")
            if dnv > tnv:
                flag.append("NEXT_VALUE")
            if dlb > tnl:
                flag.append("LABELS")
            if dmax >= tnv:
                flag.append("VALUE>=T.nv")
            print("%-6s %-28s call %d D=%d/%d/%d/lb%d T=%d/%d/%d %s" % (
                cfg, p.name, c, dc, dnv, int(D["h"]["nl"]), dlb, tc, tnv, tnl, " ".join(flag)))
            if flag:
                worst += 1
print("ops:", sorted(ops))
print("records needing more than T:", worst)
