#!/usr/bin/env python3
"""k7an.py <pdir> <fdir> [name ...]: compare the matcher-entry MIR (kd.sh dumps, first call) of parent vs flip.

Aligns the two insn lists on a value-free key (difflib), then reports per function: counts, nop delta and
every hunk: N (nop-only), F (same opcode/operands, other fields differ: listed), R (real insns differ).
With -v prints the insns of each hunk. Read-only.
"""
import difflib
import re
import sys
from pathlib import Path

I = re.compile(r"^;K7I (\d+) (\S+) (.*)$")
KV = re.compile(r"(\w+)=(\S*)")
VALF = ("d", "s")
IGN = ("lb",)


def parse(path):
    calls, cur = [], None
    for line in path.read_text(errors="replace").splitlines():
        if line.startswith(";K7E "):
            cur = []
            calls.append(cur)
        elif line.startswith(";K7I ") and cur is not None:
            m = I.match(line)
            f = dict(KV.findall(m.group(3)))
            f["op"] = m.group(2)
            cur.append(f)
    return calls


def key(f):
    return tuple((k, v) for k, v in sorted(f.items()) if k not in VALF and k not in IGN and not k.startswith("d") and k not in ("ph", "sc"))


def short(f):
    s = "%s d=%s s=%s t=%s" % (f["op"], f["d"], f["s"], f["t"])
    if f["im"] != "0":
        s += " im=" + f["im"]
    for k in ("ms", "so", "ob", "n", "dot", "dit", "dct", "dpd"):
        if f.get(k) not in ("0", "-1", "", None):
            s += " %s=%s" % (k, f[k])
    return s


def diffields(a, b):
    out = []
    for k in sorted(set(a) | set(b)):
        if k in VALF or k in IGN or k in ("ph", "sc"):
            continue
        if a.get(k) != b.get(k):
            out.append("%s:%s->%s" % (k, a.get(k), b.get(k)))
    return out


def main():
    args = sys.argv[1:]
    verbose = "-v" in args
    args = [a for a in args if a != "-v"]
    pdir, fdir = Path(args[0]), Path(args[1])
    names = args[2:] or sorted(p.stem for p in pdir.glob("*.k7"))
    for name in names:
        P, F = parse(pdir / (name + ".k7")), parse(fdir / (name + ".k7"))
        if not P or not F:
            print(name, "no-dump")
            continue
        p, f = P[0], F[0]
        pn = sum(1 for x in p if x["op"] == "nop")
        fn = sum(1 for x in f if x["op"] == "nop")
        sm = difflib.SequenceMatcher(None, [key(x) for x in p], [key(x) for x in f], autojunk=False)
        hunks = []
        for tag, i1, i2, j1, j2 in sm.get_opcodes():
            if tag == "equal":
                continue
            A, B = p[i1:i2], f[j1:j2]
            ra = [x for x in A if x["op"] != "nop"]
            rb = [x for x in B if x["op"] != "nop"]
            if not ra and not rb:
                cls = "N"
            elif len(ra) == len(rb) and all(x["op"] == y["op"] for x, y in zip(ra, rb)):
                cls = "F"
            else:
                cls = "R"
            hunks.append((cls, i1, i2, j1, j2, A, B))
        cnt = {c: sum(1 for h in hunks if h[0] == c) for c in "NFR"}
        print("%-24s p=%d/%dnop f=%d/%dnop real %d->%d hunks N%d F%d R%d" % (
            name, len(p), pn, len(f), fn, len(p) - pn, len(f) - fn, cnt["N"], cnt["F"], cnt["R"]))
        if verbose:
            for cls, i1, i2, j1, j2, A, B in hunks:
                print("  %s p[%d:%d] f[%d:%d]" % (cls, i1, i2, j1, j2))
                if cls == "F":
                    ra = [x for x in A if x["op"] != "nop"]
                    rb = [x for x in B if x["op"] != "nop"]
                    for x, y in zip(ra, rb):
                        print("     %s | %s" % (short(x), " ".join(diffields(x, y))))
                    if len(A) != len(B):
                        print("     nops %d -> %d" % (len(A) - len(ra), len(B) - len(rb)))
                else:
                    for x in A:
                        print("    - " + short(x))
                    for y in B:
                        print("    + " + short(y))


main()
