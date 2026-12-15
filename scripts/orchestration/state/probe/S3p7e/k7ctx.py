#!/usr/bin/env python3
"""k7ctx.py <k7file> <idx>[,<idx>...] [radius]: print the matcher-entry MIR (first call) around insns and the users of their dst."""
import re
import sys
from pathlib import Path

I = re.compile(r"^;K7I (\d+) (\S+) (.*)$")
KV = re.compile(r"(\w+)=(\S*)")


def parse(path):
    calls, cur = [], None
    for line in Path(path).read_text(errors="replace").splitlines():
        if line.startswith(";K7E "):
            cur = []
            calls.append(cur)
        elif line.startswith(";K7I ") and cur is not None:
            m = I.match(line)
            f = dict(KV.findall(m.group(3)))
            f["op"] = m.group(2)
            cur.append(f)
    return calls[0]


def short(i, f):
    s = "%4d %s d=%s s=%s t=%s" % (i, f["op"], f["d"], f["s"], f["t"])
    for k in ("im", "ms", "so", "ob", "mf", "n", "dot", "dit", "dct", "dpd"):
        if f.get(k) not in ("0", "-1", "", None):
            s += " %s=%s" % (k, f[k])
    return s


ins = parse(sys.argv[1])
rad = int(sys.argv[3]) if len(sys.argv) > 3 else 2
for idx in map(int, sys.argv[2].split(",")):
    print("--- %d" % idx)
    for i in range(max(0, idx - rad), min(len(ins), idx + rad + 1)):
        print(("> " if i == idx else "  ") + short(i, ins[i]))
    d = ins[idx]["d"]
    for i, f in enumerate(ins):
        if d != "-1" and d in f["s"].split(","):
            print("  use " + short(i, f))
