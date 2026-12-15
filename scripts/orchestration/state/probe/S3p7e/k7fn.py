#!/usr/bin/env python3
"""k7fn.py <dump> <function> [call]: compact matcher-entry MIR of one function (call index within that function)."""
import re
import sys

I = re.compile(r"^;K7I (\d+) (\S+) (.*)$")
KV = re.compile(r"(\w+)=(\S*)")
path, fn = sys.argv[1], sys.argv[2]
want = int(sys.argv[3]) if len(sys.argv) > 3 else 0
cur, n = False, -1
for line in open(path, errors="replace"):
    if line.startswith(";K7E "):
        cur = line.split()[1] == "function=" + fn
        if cur:
            n += 1
            if n == want:
                print(line.strip())
        continue
    if cur and n == want:
        m = I.match(line)
        if not m:
            continue
        f = dict(KV.findall(m.group(3)))
        if m.group(2) == "nop":
            continue
        s = "%4s %s d=%s s=%s t=%s" % (m.group(1), m.group(2), f["d"], f["s"], f["t"])
        for k in ("im", "ms", "so", "ob", "mf", "n", "dot", "dit", "dct", "nc"):
            if f.get(k) not in ("0", "-1", "", None):
                s += " %s=%s" % (k, f[k])
        print(s)
