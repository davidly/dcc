#!/usr/bin/env python3
"""gen-adv.py N OUT.c: N small functions and N globals, typedefs and struct definitions capped at the compiler limits."""
import sys

n = int(sys.argv[1])
nt = min(n // 3, 500)
ns = min(n // 3, 250)
out = []
for i in range(nt):
    out.append("typedef int T%d;\n" % i)
for i in range(ns):
    out.append("struct S%d { int a; int b; };\n" % i)
for i in range(n):
    out.append("int g%d = %d;\n" % (i, i))
for i in range(n):
    out.append("int f%d(int x)\n{\n    T%d y = x + g%d;\n    struct S%d s;\n    s.a = y;\n    s.b = %d;\n"
               "    { int z = s.a + s.b; if (z > 3) { int w = z * 2; y += w; } }\n    return y;\n}\n"
               % (i, i % nt, i, i % ns, i))
out.append("int main(void)\n{\n    int r = 0;\n")
for i in range(0, n, 97):
    out.append("    r += f%d(r);\n" % i)
out.append("    return r;\n}\n")
open(sys.argv[2], "w").write("".join(out))
