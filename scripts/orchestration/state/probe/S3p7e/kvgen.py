#!/usr/bin/env python3
"""kvgen.py <pdir> <fdir> <out.inc> [name ...]: generate the S3p7e kernel-view table.

For each K function (kd.sh dumps; call 0 = the first matcher entry) it pairs the typed (flip) MIR T with the
parent's kernel-dialect MIR D, and records how to rebuild D from T: per D insn the T source index (or a nop
template), value and index maps (runs) and the remaining field overrides. Prints per function the override
census by field (the 'edit kinds'). With no names: all *.k7 in pdir. Writes an empty table if nothing given.
"""
import difflib
import re
import sys
from pathlib import Path

I = re.compile(r"^;K7I (\d+) (\S+) (.*)$")
E = re.compile(r"^;K7E (.*)$")
KV = re.compile(r"(\w+)=(\S*)")
FIELDS = ["op", "d", "s1", "s2", "t", "im", "lb", "ph1", "ph2", "sc0", "sc1", "scn", "ob", "ms", "mf", "pv",
          "pq", "bw", "bs", "bm", "so", "it", "nc", "dm", "wp", "ps", "po", "dpd", "dot", "dit", "dct", "n", "bn"]
SKIP = set()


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
            r = {"op": m.group(2), "d": f["d"], "t": f["t"], "im": f["im"], "lb": f["lb"], "ob": f["ob"],
                 "ms": f["ms"], "mf": f["mf"], "pv": f["pv"], "pq": f["pq"], "so": f["so"], "it": f["it"],
                 "nc": f["nc"], "dm": f["dm"], "wp": f["wp"], "ps": f["ps"], "po": f["po"], "dpd": f["dpd"],
                 "dot": f["dot"], "dit": f["dit"], "dct": f["dct"], "n": f.get("n", ""), "bn": f.get("bn", "")}
            r["s1"], r["s2"] = f["s"].split(",")
            r["ph1"], r["ph2"] = f["ph"].split(",")
            sc, r["scn"] = f["sc"].split("/")
            r["sc0"], r["sc1"] = sc.split(",")
            r["bw"], r["bs"], r["bm"] = f["bw"].split(",")
            cur["i"].append(r)
    return calls


def key(x):
    return (x["op"], x["t"], x["im"], x["ms"], x["ob"], x["n"], x["so"])


def pair(D, T):
    """Returns src[i] = T index for every D insn i, or -1 (nop template)."""
    src = [-1] * len(D)
    sm = difflib.SequenceMatcher(None, [key(x) for x in D], [key(x) for x in T], autojunk=False)
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            for k in range(i2 - i1):
                src[i1 + k] = j1 + k
            continue
        used = set()
        s2 = difflib.SequenceMatcher(None, [D[i]["op"] for i in range(i1, i2)],
                                     [T[j]["op"] for j in range(j1, j2)], autojunk=False)
        for t2, a1, a2, b1, b2 in s2.get_opcodes():
            if t2 == "equal":
                for k in range(a2 - a1):
                    src[i1 + a1 + k] = j1 + b1 + k
                    used.add(j1 + b1 + k)
        spare = [j for j in range(j1, j2) if j not in used and T[j]["op"] == "nop"]
        for i in range(i1, i2):
            if src[i] < 0:
                if D[i]["op"] != "nop":
                    raise SystemExit("unpaired real D insn %d %s" % (i, D[i]["op"]))
                if spare:
                    src[i] = spare.pop(0)
    return src


def runs(m):
    out = []
    for a in sorted(m):
        b = m[a]
        if out and out[-1][0] + out[-1][2] == a and out[-1][1] + out[-1][2] == b:
            out[-1][2] += 1
        else:
            out.append([a, b, 1])
    return out


def mapv(rs, v):
    v = int(v)
    if v < 0:
        return v
    for a, b, c in rs:
        if a <= v < a + c:
            return v - a + b
    return v


def nopdrop(D, T, src):
    """Keep every dropped T insn as a nop at its T position (P2-style fold) instead of removing it."""
    used = set(j for j in src if j >= 0)
    order = []  # (T position key, kind, payload)
    for i, j in enumerate(src):
        order.append(((j if j >= 0 else None), i))
    # place dropped T insns before the D insn that pairs with the next paired T index
    nxt = {}
    pos_of_t = {j: i for i, j in enumerate(src) if j >= 0}
    for j in range(len(T)):
        if j in used:
            continue
        k = j + 1
        while k < len(T) and k not in pos_of_t:
            k += 1
        nxt.setdefault(pos_of_t.get(k, len(D)), []).append(j)
    newD, newsrc, dmap = [], [], {}
    for i in range(len(D) + 1):
        for j in nxt.get(i, []):
            r = dict(T[j])
            r.update(op="nop", d="-1", s1="-1", s2="-1")
            newD.append(r)
            newsrc.append(j)
        if i < len(D):
            dmap[i] = len(newD)
            newD.append(dict(D[i]))
            newsrc.append(src[i])
    for k, r in enumerate(newD):
        if newsrc[k] >= 0 and r["op"] == "nop" and k not in dmap.values():
            r["sc0"], r["sc1"], r["scn"] = str(k + 1), "0", "1"
            continue
        n = int(r["scn"])
        if n > 0:
            r["sc0"] = str(dmap.get(int(r["sc0"]), int(r["sc0"])))
        if n > 1:
            r["sc1"] = str(dmap.get(int(r["sc1"]), int(r["sc1"])))
        if int(r["wp"]) > 0:
            r["wp"] = str(dmap.get(int(r["wp"]) - 1, int(r["wp"]) - 1) + 1)
    return newD, newsrc


def build(D, T, src):
    vmap, imap = {}, {}
    for i, j in enumerate(src):
        if j >= 0:
            imap[j] = i
        if j >= 0 and D[i]["op"] == T[j]["op"]:
            if D[i]["d"] != "-1" and T[j]["d"] != "-1":
                vmap[int(T[j]["d"])] = int(D[i]["d"])
    vr, ir = runs(vmap), runs(imap)
    ovr = []
    for i, j in enumerate(src):
        if j >= 0:
            r = dict(T[j])
            for f in ("d", "s1", "s2"):
                r[f] = str(mapv(vr, r[f]))
            n = int(r["scn"])
            if n > 0:
                r["sc0"] = str(mapv(ir, r["sc0"]))
            if n > 1:
                r["sc1"] = str(mapv(ir, r["sc1"]))
            if int(r["wp"]) > 0:
                r["wp"] = str(mapv(ir, int(r["wp"]) - 1) + 1)
        else:
            r = {f: "0" for f in FIELDS}
            r.update(op="nop", d="-1", s1="-1", s2="-1", lb="-1", ph1="-1", ph2="-1", ob="-1", n="", bn="")
        for f in FIELDS:
            if f in SKIP or ("nop:*" in SKIP and D[i]["op"] == "nop"):
                continue
            if r[f] != D[i][f]:
                if f == "op":
                    if D[i]["op"] == "nop":
                        ovr.append((i, f, "0"))
                        continue
                    raise SystemExit("opcode override needed at %d" % i)
                ovr.append((i, f, D[i][f]))
    return vr, ir, ovr


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    pdir, fdir, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    names = sys.argv[4:]
    table = "mir_kviews"
    while names and names[0].startswith("--"):
        opt = names.pop(0)
        if opt.startswith("--skip="):
            SKIP.update(opt[7:].split(","))
        elif opt.startswith("--table="):
            table = opt[8:]
        elif opt == "--nopdrop":
            SKIP.add("@nopdrop")
    lines = ["/* generated by probe/S3p7e/kvgen.py: S3p7e kernel views (scratch) */"]
    entries = []
    for k, spec in enumerate(names):
        name, _, call = spec.partition("@")
        c = int(call or 0)
        pd, fd = pdir, fdir
        if "," in name:
            a, b, name = name.split(",")
            pd, fd = Path(a), Path(b)
        P, F = parse(pd / (name + ".k7")), parse(fd / (name + ".k7"))
        D, T = P[c]["i"], F[c]["i"]
        th, dh = F[c]["h"], P[c]["h"]
        fn = th["function"]
        src = pair(D, T)
        if "@nopdrop" in SKIP:
            D, src = nopdrop(D, T, src)
        vr, ir, ovr = build(D, T, src)
        cen = {}
        for i, f, v in ovr:
            cen[f] = cen.get(f, 0) + 1
        nsyn = sum(1 for j in src if j < 0)
        dropped = len(T) - sum(1 for j in src if j >= 0)
        print("%-26s T=%d D=%d synth-nop=%d dropped=%d vruns=%d iruns=%d overrides=%d %s" % (
            name, len(T), len(D), nsyn, dropped, len(vr), len(ir), len(ovr),
            " ".join("%s:%d" % kv for kv in sorted(cen.items()))))
        p = table + "_"
        lines.append("static const short %ssrc_%d[] = {%s};" % (p, k, ",".join(map(str, src))))
        lines.append("static const struct MirKViewMap %sval_%d[] = {%s};" % (
            p, k, ",".join("{%d,%d,%d}" % tuple(x) for x in vr) or "{0,0,0}"))
        lines.append("static const struct MirKViewMap %sidx_%d[] = {%s};" % (
            p, k, ",".join("{%d,%d,%d}" % tuple(x) for x in ir) or "{0,0,0}"))
        ol = []
        for i, f, v in ovr:
            if f in ("n", "bn"):
                ol.append("{%d,KV_%s,0,%s}" % (i, f.upper(), cstr(v)))
            else:
                ol.append("{%d,KV_%s,%sL,0}" % (i, f.upper(), v))
        lines.append("static const struct MirKViewOverride %sovr_%d[] = {%s};" % (p, k, ",".join(ol) or "{0,0,0,0}"))
        entries.append("{%s,%s,%s,%sULL,%d,%s,%ssrc_%d,%sval_%d,%d,%sidx_%d,%d,%sovr_%d,%d}" % (
            cstr(fn), th["count"], th["nv"], th["dg"], len(D), dh["nv"], p, k, p, k, len(vr), p, k, len(ir),
            p, k, len(ovr)))
    entries.append("{0,0,0,0ULL,0,0,0,0,0,0,0,0,0}")
    lines.append("static const struct MirKView %s[] = {\n    " % table + ",\n    ".join(entries) + "\n};")
    out.write_text("\n".join(lines) + "\n")


main()
