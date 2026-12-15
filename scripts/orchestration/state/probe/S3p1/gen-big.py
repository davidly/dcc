#!/usr/bin/env python3
"""gen-big.py N OUT.c: one function with N statements and nested blocks that declare locals."""
import sys

n = int(sys.argv[1])
out = ["int main(void)\n{\n    int r = 0;\n"]
for i in range(n):
    out.append("    { int a%d = r + %d; { int b%d = a%d * 2; r += b%d; } }\n" % (i, i, i, i, i))
out.append("    return r;\n}\n")
open(sys.argv[2], "w").write("".join(out))
