#!/usr/bin/env python3
"""dom.py <par.mac> <flip.mac> [func ...]: per changed function, is the parent code an order-preserving
subsequence of the flip code with the same control skeleton (labels, jumps, calls, returns)?  That is
the "pointwise dominance" test: if yes, the parent code executes a subset of the flip code's instructions
on every path, so it can be selected without any cycle or byte increase (nopeep).  ix offsets and frame
sizes are normalised.  Prints DOM / NODOM / FLIPBETTER per function with line counts."""
import re
import sys

CTRL = re.compile(r"^(jp|jr|djnz|call|ret|rst)\b|^L:$|^[A-Za-z_?@$][\w?@$]*:$")


def norm(line):
    line = re.sub(r"L\d+", "L", line.strip())
    line = re.sub(r"\(ix[+-]\d+\)", "(ix+d)", line)
    line = re.sub(r"^ld hl,-\d+$", "ld hl,-N", line)
    return line


def funcs(path):
    out, cur = {}, None
    for line in open(path, errors="replace"):
        if line.startswith(";@dcc.lto begin ") or line.startswith("; static function "):
            name = line.split()[-1]
            if line.startswith("; static function ") and cur is not None:
                out[name] = out.pop(cur, [])
            cur = name
            out.setdefault(cur, [])
            continue
        if line.startswith(";@dcc.lto end"):
            cur = None
            continue
        if cur is not None and (line.startswith("\t") or re.match(r"^[A-Za-z_?@$][\w?@$]*:", line)):
            if line.startswith("\t;") or line.startswith("\textrn") or line.startswith("\tpublic"):
                continue
            out[cur].append(norm(line))
    return out


def subseq(a, b):
    """a subsequence of b (greedy is optimal for subsequence tests); returns unmatched b lines or None."""
    j, unmatched = 0, []
    for x in a:
        while j < len(b) and b[j] != x:
            unmatched.append(b[j])
            j += 1
        if j == len(b):
            return None
        j += 1
    unmatched.extend(b[j:])
    return unmatched


p, f = funcs(sys.argv[1]), funcs(sys.argv[2])
want = sys.argv[3:]
for name in p:
    if name not in f or p[name] == f[name] or (want and name not in want and name.lstrip("_") not in want):
        continue
    extra = subseq(p[name], f[name])
    if extra is not None and not any(CTRL.match(x) for x in extra):
        verdict = "DOM"
    elif subseq(f[name], p[name]) is not None:
        verdict = "FLIPSUB"
    else:
        verdict = "NODOM"
    skel = [x for x in p[name] if CTRL.match(x)] == [x for x in f[name] if CTRL.match(x)]
    print("%-8s %-34s %4d -> %4d skeleton=%s" % (verdict, name, len(p[name]), len(f[name]),
                                                  "same" if skel else "diff"))
