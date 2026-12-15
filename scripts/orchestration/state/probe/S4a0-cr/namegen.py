#!/usr/bin/env python3
"""namegen.py : write names/n<L>_<shape>.c for hider name lengths 28..62 (long-name alias and barrier-name probes)."""
import sys
from pathlib import Path
OUT = Path(__file__).parent / "names"
OUT.mkdir(exist_ok=True)

def name(L):
    return ("n" * (L - 2)) + "_x"

# range-cut family: eligible block hider, if before a later loop in the same block, nested loops
CUT = """\
int g(int n)
{
    int %(N)s = 1, s = 0, i = 0;
    {
        int %(N)s = 5;
        if (n > 2) s++; else s--;
        while (i < n) { s += i; i++; }
        i = 0;
        do { s += 2; i++; } while (i < n);
    }
    s += %(N)s;
    return s;
}
int h(int n)
{
    int %(N)s = 1, s = 0, i = 0, j;
    {
        int %(N)s = 5;
        while (i < n) {
            if (s > 3) s--;
            j = 0;
            while (j < n) { s += j; j++; }
            i++;
        }
    }
    return s + %(N)s;
}
int main(void) { return g(3) + h(2); }
"""
CUT_FOR = """\
int g(int n)
{
    int %(N)s = 1, s = 0, i = 0;
    for (int %(N)s = 0; %(N)s < 0; %(N)s++) { s++; }
    {
        int *%(N)s = &s;
        if (n > 2) s++;
        while (i < n) { s += i; i++; }
    }
    return s + %(N)s;
}
int main(void) { return g(3); }
"""
# barrier family: outer eligible hider block, inner anonymous-struct (barrier span) hider, loop in the inner block
def barrier(kind):
    inner = {"anon": "struct { int q; } %(N)s = { 3 };",
             "union": "union { int q; char c; } %(N)s = { 3 };",
             "typedef": "typedef int T1; T1 %(N)s = 3;",
             "sa": "_Static_assert(1, \"x\"); int %(N)s = 3;"}[kind]
    return """\
int g(int n)
{
    int %(N)s = 1, s = 0, i = 0;
    {
        int *%(N)s = &s;
        {
            """ + inner + """
            while (i < n) { s += i; i++; }
        }
        while (i < n + 2) { s += 2; i++; }
    }
    return s + %(N)s;
}
int main(void) { return g(3); }
"""

for L in range(28, 63):
    N = name(L)
    for tag, src in (("cut", CUT), ("cutfor", CUT_FOR), ("anon", barrier("anon")), ("union", barrier("union")),
                     ("typedef", barrier("typedef")), ("sa", barrier("sa"))):
        (OUT / ("n%d_%s.c" % (L, tag))).write_text(src % {"N": N})
print("wrote", len(list(OUT.glob("*.c"))))
