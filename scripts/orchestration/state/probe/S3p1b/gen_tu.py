#!/usr/bin/env python3
# gen_tu.py NSTRUCT NFIELD NTYPEDEF NFUNC M out.c : many structs/typedefs, then NFUNC functions with M rejected blocks
import sys

ns, nf, nt, nfunc, m = [int(x) for x in sys.argv[1:6]]
out = sys.argv[6]
L = []
for i in range(ns):
    L.append('struct S%d { %s };' % (i, ' '.join('int f%d;' % k for k in range(nf))))
for i in range(nt):
    L.append('typedef int T%d;' % i)
L.append('int gg;')
for i in range(nfunc):
    L.append('int fn%d(int n)\n{\n    int s = gg;' % i)
    for j in range(m):
        L.append('    {\n      enum { a = 1 };\n      for (long a = 0; a < n; a++) {\n        int t = (int)a + %d;\n        s += t;\n      }\n    }' % j)
    L.append('    return s;\n}')
L.append('int main(void) { return fn0(3) & 1; }')
open(out, 'w').write('\n'.join(L) + '\n')
