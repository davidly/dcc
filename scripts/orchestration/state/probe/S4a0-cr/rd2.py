#!/usr/bin/env python3
"""rd2.py OUTDIR : INVALID same-scope redeclarations dcc silently accepts: outer hider, then in one inner block
`first; second;` with the same spelling, then a loop.  Every declaration is used after the loop."""
import os, sys
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
kinds = {
    "int": ("int d = 3;", "acc += d;"),
    "ptr": ("int *d = g;", "acc += *d;"),
    "arr": ("int d[4] = { 1, 2, 3, 4 };", "acc += d[1];"),
    "flt": ("float d = 2.5f;", "acc += (int)d;"),
    "st": ("struct S d = { 8 };", "acc += d.x;"),
    "vol": ("volatile int d = 3;", "acc += d;"),
    "sta": ("static int d = 3;", "acc += d;"),
    "vla": ("int d[n];", "d[0] = 1; acc += d[0];"),
    "fp": ("int (*d)(int) = fnh;", "acc += d(1);"),
    "un": ("union U d;", "d.i = 1; acc += d.i;"),
    "pr": ("int d;", ""),
}
outer = {"int": ("int d = 1;", "acc += d;"), "arr": ("int d[4] = { 5, 6, 7, 8 };", "acc += d[2];")}
mid = {"st": ("struct S d = { 7 };", "acc += d.x;"), "ptr": ("int *d = g;", "acc += *d;"), "int": ("int d = 4;", "acc += d;")}
kinds.pop("pr")
kinds["none"] = ("", "")
loops = {
    "w": "i = 0; while (i < n) { i++; acc += g[i & 3]; }",
    "f": "for (i = 0; i < n; i++) { acc += g[i & 3]; }",
}
k = 0
for on, (od, ou) in outer.items():
  for mn, (md, mu) in mid.items():
    for a, (ad, au) in kinds.items():
        for b, (bd, bu) in kinds.items():
            if a == "none":
                continue
            for ln, lp in loops.items():
                for pos in ("before", "between"):
                    if pos == "before":
                        body = "%s\n            %s\n            %s\n            %s\n            %s\n" % (ad, bd, lp, au, bu)
                    else:
                        body = "%s\n            %s\n            %s\n            %s\n            %s\n" % (ad, lp, bd, au, bu)
                    src = ("struct S { int x; };\nunion U { int i; char c[4]; };\nint g[8];\nint acc;\n"
                           "int fnh(int v) { return v + 1; }\n"
                           "int f(int n)\n{\n    int i;\n    %s\n    {\n        %s\n        {\n            %s        }\n        %s\n    }\n    %s\n    return acc + i;\n}\n"
                           "int main(void) { return f(3); }\n") % (od, md, body, mu, ou)
                    with open(os.path.join(out, "r%05d.c" % k), "w") as fh:
                        fh.write(src)
                    k += 1
print(k, "files")
