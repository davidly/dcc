#!/usr/bin/env python3
"""cv.py <base.rep> <flip.rep> : multiset delta of explicit conversion unaries (consumer opcode, src type -> dst type)
between two DCC_MIR_REPORT dumps, per function (nops ignored).  Diagnostic, read-only; prints to stdout.
Usage: cv.py base.rep flip.rep [--funcs]"""
import re
import sys
from collections import Counter

LINE = re.compile(r"^;\s+(\d+) (\S+)\s*(.*?)\s*(?:; live.*)?$")
VAL = re.compile(r"\bv(\d+)\b")
TYP = re.compile(r"\btype=(\d+)\b")


def parse(path):
    funcs, cur = {}, None
    for line in open(path, errors="replace"):
        line = line.rstrip("\n")
        if line.startswith("; MIR function="):
            cur = line.split()[2].split("=", 1)[1]
            funcs[cur] = []
            continue
        m = LINE.match(line)
        if m and cur is not None:
            funcs[cur].append((m.group(2), m.group(3)))
        else:
            cur = None
    return funcs


def tname(t):
    if t == "?":
        return "?"
    t = int(t)
    if t & (16 | 64):
        return "ptr"
    if t & 128:
        return "struct"
    base = {1: "i8", 2: "i16", 3: "void", 4: "i32", 5: "f32", 6: "bool"}.get(t & 15, "?")
    return ("u" if t & 32 else "s") + base[1:] if base[0] == "i" else base


def convs(insns):
    deftype, defop = {}, {}
    rows = []
    for op, rest in insns:
        if op == "nop":
            continue
        m = re.match(r"(v\d+) = (.*)", rest)
        dst = m.group(1) if m else None
        if dst:
            t = TYP.search(rest)
            deftype[dst] = t.group(1) if t else "?"
            defop[dst] = op
        rows.append((op, dst, rest))
    out = Counter()
    for i, (op, dst, rest) in enumerate(rows):
        if op != "unary" or "op=0" not in rest or dst is None:
            continue
        srcs = VAL.findall(rest.split("=", 1)[1].split("type=")[0])
        if not srcs:
            continue
        src = "v" + srcs[0]
        consumer = "none"
        for op2, d2, r2 in rows[i + 1:]:
            if re.search(r"\b%s\b" % dst, r2.split("=", 1)[1] if d2 else r2):
                consumer = op2
                if op2 == "binary":
                    mm = re.search(r"op=(\d+)", r2)
                    consumer = "binary%s" % (mm.group(1) if mm else "")
                if op2 in ("storeind", "store"):
                    pass
                break
        out[(consumer, tname(deftype.get(src, "?")), tname(deftype.get(dst, "?")))] += 1
    return out


def main():
    a, b = parse(sys.argv[1]), parse(sys.argv[2])
    show = "--funcs" in sys.argv
    total = Counter()
    for f in sorted(a):
        if f not in b:
            continue
        ca, cb = convs(a[f]), convs(b[f])
        d = Counter(cb)
        d.subtract(ca)
        d = {k: v for k, v in d.items() if v}
        if d and show:
            print(f, sorted(d.items()))
        for k, v in d.items():
            total[k] += v
    for k, v in sorted(total.items(), key=lambda kv: -abs(kv[1])):
        print("%+5d  consumer=%-10s %s -> %s" % (v, k[0], k[1], k[2]))


main()
