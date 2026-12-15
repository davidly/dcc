#!/usr/bin/env python3
"""T2a semantic matrix: compound shifts (<<= >>=) of a narrower left by a nested-block long/unsigned long
count reached through a comma expression (the reviewer's gen3 matrix), run on the parent and the fixed dcc.

usage: matrix.py OUTDIR PARENT_REPO FIXED_REPO [--chunk N] [--modes peep,nopeep] [--limit K]

For each left type and chunk of functions it writes a runnable program that prints one hash line per
function over a fixed input set (counts 0..14), builds it with dccmake (peep and nopeep), runs it under
ntvcm, and compares both compilers' output to a Python model of C semantics with 16-bit int.
It also reports COM-size deltas and how many functions of the plain .MAC differ.
"""
import os
import re
import subprocess
import sys

LT = [
    ("char", 8, True), ("unsigned char", 8, False), ("short", 16, True),
    ("unsigned short", 16, False), ("int", 16, True), ("unsigned", 16, False),
]
CT = ["long", "unsigned long"]
LEFT = {
    "pa": ("", "", "a"),
    "gl": ("LT gx;", "gx = a;", "gx"),
    "sm": ("struct SM { LT m; };", "struct SM s; s.m = a;", "s.m"),
    "ar": ("", "LT arr[3]; arr[1] = a;", "arr[1]"),
    "pt": ("", "LT v = a; LT *px = &v;", "*px"),
    "st": ("", "static LT v; v = a;", "v"),
    "rg": ("", "register LT v = a;", "v"),
    "gp": ("LT gv; LT *gpx = &gv;", "gv = a;", "*gpx"),
    "sa": ("struct SA { LT m; }; struct SA gs;", "gs.m = a;", "gs.m"),
}
# key: (open, count expression, close, count value as a function of the argument c)
CNT = {
    "c1": ("{ CT y = b;", "(y, y)", "}", lambda c: c),
    "c2": ("{ CT y = b;", "(a, y)", "}", lambda c: c),
    "c3": ("{ CT y = b; CT z = b;", "(z, y)", "}", lambda c: c),
    "c4": ("{ CT y = b; CT *py = &y;", "(0, *py)", "}", lambda c: c),
    "c5": ("{ CT y[2]; y[1] = b;", "(1, y[1])", "}", lambda c: c),
    "c6": ("{ struct SCX t; t.n = b;", "(1, t.n)", "}", lambda c: c),
    "c7": ("{ CT y = b;", "(y = 3, y)", "}", lambda c: 3),
    "c8": ("{ CT y = b;", "(y++, y)", "}", lambda c: c + 1),
    "c9": ("{ CT y = b;", "(y, y, y)", "}", lambda c: c),
    "ca": ("{ CT y = b;", "((y))", "}", lambda c: c),
    "cb": ("{ CT y = b;", "(y ? (y, y) : 1)", "}", lambda c: c if c else 1),
    "cc": ("{ CT y = b; CT z = b;", "(y + z, y)", "}", lambda c: c),
    "cd": ("{ CT y = b;", "(y, (long)y)", "}", lambda c: c),
    "ce": ("{ CT y = b;", "(a ? y : y)", "}", lambda c: c),
    "cf": ("{ CT y = b;", "(y, y) & 7", "}", lambda c: c & 7),
}
OPS = ["<<=", ">>="]
COUNTS = 15


def inputs(bits):
    if bits == 8:
        return [0x34, 0xa5, 0xff, 0x80, 0x00, 0x01, 0x7f]
    return [0x1234, 0xa5a5, 0xffff, 0x8000, 0x0000, 0x0001, 0x7fff]


def wrap(v, bits, signed):
    v &= (1 << bits) - 1
    if signed and v >> (bits - 1):
        v -= 1 << bits
    return v


def model(bits, signed, a, op, cnt):
    # promotion with 16-bit int: types narrower than int and short promote to signed int,
    # unsigned short and unsigned stay unsigned 16-bit
    if bits == 8 or (bits == 16 and signed):
        p = wrap(a, 16, True) if bits == 16 else wrap(a, bits, signed)
        psigned = True
    else:
        p = wrap(a, 16, False)
        psigned = False
    v = (p << cnt) if op == "<<=" else (p >> cnt)
    v = wrap(v, bits, signed)
    return v & 0xffffffff


def functions(lname):
    out = []
    n = 0
    for lkey, (g, d, lv) in LEFT.items():
        for ckey, (co, ce, cc, cfun) in CNT.items():
            for ct in CT:
                for op in OPS:
                    for used in (0, 1):
                        g2 = g.replace("LT", lname)
                        d2 = d.replace("LT", lname)
                        co2 = co.replace("CT", ct).replace("SCX", "SCL" if ct == "long" else "SCU")
                        if used:
                            stmt = "return (unsigned long)(%s %s %s);" % (lv, op, ce)
                        else:
                            stmt = "%s %s %s; return (unsigned long)%s;" % (lv, op, ce, lv)
                        text = "unsigned long f%d(%s a, %s b)\n{\n  %s\n  %s %s %s\n  return 0;\n}\n" % (
                            n, lname, ct, d2, co2, stmt, cc)
                        out.append((n, g2, text, ct, op, cfun))
                        n += 1
    return out


def program(lname, bits, signed, funcs):
    gl = sorted(set(f[1] for f in funcs if f[1]))
    ins = inputs(bits)
    arr = ", ".join(str(wrap(v, bits, signed)) for v in ins)
    t = ["#include <stdio.h>", "struct SCL { long n; };", "struct SCU { unsigned long n; };"]
    t += gl
    t.append("static %s A[%d] = { %s };" % (lname, len(ins), arr))
    t.append("static unsigned long h;")
    t.append("static int i, c;")
    t.append("#define H(N, F, CT) h = 0; for (i = 0; i < %d; i++) for (c = 0; c < %d; c++) "
             "h = h * 31UL + F(A[i], (CT)c); printf(\"%%d %%lx\\n\", N, h);" % (len(ins), COUNTS))
    for f in funcs:
        t.append(f[2])
    t.append("int main(void)\n{")
    for f in funcs:
        t.append("  H(%d, f%d, %s)" % (f[0], f[0], f[3]))
    t.append("  return 0;\n}")
    return "\n".join(t) + "\n"


def expected(bits, signed, funcs):
    lines = []
    ins = inputs(bits)
    for n, g, text, ct, op, cfun in funcs:
        h = 0
        for a in ins:
            for c in range(COUNTS):
                r = model(bits, signed, a, op, cfun(c))
                h = (h * 31 + r) & 0xffffffff
        lines.append("%d %x" % (n, h))
    return lines


def build(repo, src, bdir, peep):
    os.makedirs(bdir, exist_ok=True)
    r = subprocess.run(
        ["./dccmake", "dcc-input=" + src, "dcc-output=T", "dcc-build-dir=" + bdir,
         "dcc-peep=" + ("true" if peep else "false"), "dcc-stack-check=false", "dcc-stack-bytes=4096",
         "dcc-floatio=true", "dcc-flongio=true", "ntvcm-tool=ntvcm"],
        cwd=repo, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    com = os.path.join(bdir, "T.COM")
    if r.returncode != 0 or not os.path.exists(com):
        return None, r.stdout.decode(errors="replace")[-400:]
    return com, ""


def run(com):
    r = subprocess.run(["/home/dave/GitHub/ntvcm/ntvcm", "-s:0", com], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=600)
    return r.stdout.decode(errors="replace").replace("\r", "").split("\n"), r.returncode


def mac_functions(path):
    chunks = {}
    cur = None
    for line in open(path, errors="replace"):
        m = re.match(r"^(_[A-Za-z0-9]\w*):", line)
        if m:
            cur = m.group(1)
            chunks[cur] = []
            continue
        if cur is None:
            continue
        line = line.split(";")[0].rstrip()
        line = re.sub(r"\bL\d+\b", "L", line)
        if line:
            chunks[cur].append(line)
    return chunks


def main():
    out = os.path.abspath(sys.argv[1])
    parent = os.path.abspath(sys.argv[2])
    fixed = os.path.abspath(sys.argv[3])
    chunk = 90
    modes = ["peep", "nopeep"]
    limit = None
    argv = sys.argv[4:]
    while argv:
        o = argv.pop(0)
        if o == "--chunk":
            chunk = int(argv.pop(0))
        elif o == "--modes":
            modes = argv.pop(0).split(",")
        elif o == "--limit":
            limit = int(argv.pop(0))
    os.makedirs(out, exist_ok=True)
    total = bad_result = bad_expect = mac_diff = mac_total = 0
    size = {}
    done = 0
    for li, (lname, bits, signed) in enumerate(LT):
        funcs = functions(lname)
        for ci in range(0, len(funcs), chunk):
            part = funcs[ci:ci + chunk]
            name = "m%d_%d" % (li, ci // chunk)
            src = os.path.join(out, name + ".c")
            open(src, "w").write(program(lname, bits, signed, part))
            exp = expected(bits, signed, part)
            open(os.path.join(out, name + ".exp"), "w").write("\n".join(exp) + "\n")
            res = {}
            for mode in modes:
                for tag, repo in (("A", parent), ("B", fixed)):
                    com, err = build(repo, src, os.path.join(out, "b", name, mode + tag), mode == "peep")
                    if com is None:
                        print("BUILDFAIL", name, mode, tag, err)
                        bad_result += 1
                        continue
                    lines, rc = run(com)
                    got = [x for x in lines if x.strip()]
                    res[(mode, tag)] = got
                    size.setdefault(mode, {})[(name, tag)] = os.path.getsize(com)
                    if got != exp:
                        bad_expect += 1
                        diff = [(g, e) for g, e in zip(got, exp) if g != e][:3]
                        print("EXPECT-MISMATCH", name, mode, tag, "rc=%d" % rc, len(got), len(exp), diff)
                if (mode, "A") in res and (mode, "B") in res and res[(mode, "A")] != res[(mode, "B")]:
                    bad_result += 1
                    print("RESULT-DIFF", name, mode)
            total += len(part)
            # plain .MAC per-function comparison
            ma, mb = (os.path.join(out, name + "." + t + ".mac") for t in "AB")
            subprocess.run([os.path.join(parent, "dcc"), src, "-o", ma], cwd=parent, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=600)
            subprocess.run([os.path.join(fixed, "dcc"), src, "-o", mb], cwd=fixed, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=600)
            ca, cb = mac_functions(ma), mac_functions(mb)
            mac_total += len(ca)
            mac_diff += sum(1 for k in ca if ca[k] != cb.get(k))
            done += 1
            print("done", name, "funcs", len(part), flush=True)
            if limit is not None and done >= limit:
                break
        if limit is not None and done >= limit:
            break
    print("TOTAL functions=%d result-diffs(parent!=fixed)=%d expect-mismatches=%d" % (total, bad_result, bad_expect))
    print("MAC functions=%d differing=%d" % (mac_total, mac_diff))
    for mode in modes:
        s = size.get(mode, {})
        names = sorted(set(k[0] for k in s))
        grow = [(n, s[(n, "A")], s[(n, "B")]) for n in names if (n, "A") in s and (n, "B") in s and s[(n, "B")] > s[(n, "A")]]
        shrink = sum(1 for n in names if (n, "A") in s and (n, "B") in s and s[(n, "B")] < s[(n, "A")])
        same = sum(1 for n in names if (n, "A") in s and (n, "B") in s and s[(n, "B")] == s[(n, "A")])
        da = sum(s[(n, "A")] for n in names if (n, "A") in s and (n, "B") in s)
        db = sum(s[(n, "B")] for n in names if (n, "A") in s and (n, "B") in s)
        print("COM %s: programs=%d grew=%d smaller=%d same=%d total parent=%d fixed=%d" % (
            mode, len(names), len(grow), shrink, same, da, db), grow[:5])


main()
