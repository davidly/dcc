#!/usr/bin/env python3
"""ln.py OUTDIR : hider names of length 28..63 x hider kind x outer kind x loop shape (valid, every decl used)."""
import os, sys
out = sys.argv[1]
os.makedirs(out, exist_ok=True)


def nm(L, tag="a"):
    return (tag * (L - 2)) + "_x"


hid = {
    "int": ("int %s = 5;", "acc += %s;"),
    "arr": ("int %s[4] = { 1, 2, 3, 4 };", "acc += %s[1];"),
    "ptr": ("int *%s = g;", "acc += *%s;"),
    "st": ("struct S %s = { 4 };", "acc += %s.x;"),
    "sta": ("static int %s = 4;", "acc += %s;"),
    "flt": ("float %s = 1.5f;", "acc += (int)%s;"),
    "vol": ("volatile int %s = 2;", "acc += %s;"),
    "vla": ("int %s[n];", "%s[0] = acc; acc += %s[0];"),
    "for": (None, None),
}
outer = {
    "int": ("int %s = 1;", "acc += %s;"),
    "arr": ("int %s[4] = { 5, 6, 7, 8 };", "acc += %s[2];"),
    "st": ("struct S %s = { 9 };", "acc += %s.x;"),
}
loops = {
    "w": "i = 0; while (i < n) { i++; acc += g[i & 3] + %(U)s; }",
    "dw": "i = 0; do { i++; acc += g[i & 3] + %(U)s; } while (i < n);",
    "f": "for (i = 0; i < n; i++) { acc += g[i & 3] + %(U)s; }",
    "ifw": "if (n > 2) acc++; else acc--; i = 0; while (i < n) { i++; acc += %(U)s; }",
}
useexpr = {"int": "%s", "arr": "%s[1]", "ptr": "*%s", "st": "%s.x", "sta": "%s", "flt": "(int)%s",
           "vol": "%s", "vla": "%s[0]", "for": "%s"}
k = 0
for L in range(28, 64):
    for hn in hid:
        for on in ("int", "arr", "st"):
            for ln in ("w", "dw", "f", "ifw"):
                for om in ("fn", "blk"):
                    N = nm(L)
                    if hn == "for":
                        inner = "for (int %s = 0; %s < 2; %s++) {\n            %s\n        }" % (N, N, N, loops[ln] % {"U": N})
                    else:
                        d, u = hid[hn]
                        decl = d % N
                        use = useexpr[hn] % N
                        inner = "{\n            %s\n            %s\n            %s\n            acc += (int)sizeof(%s);\n        }" % (
                            decl, loops[ln] % {"U": use}, (u.replace("%s", N)), N)
                    od, ou = outer[on]
                    if om == "fn":
                        head = "int f(int n)\n{\n    int i;\n    %s\n    {\n        %s\n    }\n    %s\n    return acc + i;\n}\n" % (
                            od % N, inner, ou % N)
                    else:
                        head = "int f(int n)\n{\n    int i;\n    {\n        %s\n        {\n        %s\n        }\n        %s\n    }\n    return acc + i;\n}\n" % (
                            od % N, inner, ou % N)
                    src = "struct S { int x; };\nint g[8];\nint acc;\n" + head + "int main(void) { return f(3); }\n"
                    with open(os.path.join(out, "n%05d.c" % k), "w") as fh:
                        fh.write(src)
                    k += 1
print(k, "files")
