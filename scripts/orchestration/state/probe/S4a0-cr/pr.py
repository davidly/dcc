#!/usr/bin/env python3
"""pr.py OUTDIR : pruned (unused, uninitialised) inner declarations over older hiders, each loop kind."""
import os, sys
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
older = {
    "int": "int d = 3;", "ptr": "int *d = g;", "arr": "int d[4] = {1,2,3,4};", "flt": "float d = 2.5f;",
    "st": "struct S d = { 8 };", "vol": "volatile int d = 3;", "cst": "const int d = 3;",
    "sta": "static int d = 3;", "vla": "int d[n];", "fp": "int (*d)(int) = fnh;",
    "un": "union U d;",
}
pruned = {
    "int": "int d;", "ptr": "int *d;", "arr": "int d[4];", "flt": "float d;", "st": "struct S d;",
    "vol": "volatile int d;", "cst": "const int d;", "sta": "static int d;", "fp": "int (*d)(int);",
    "chr": "char d;", "un": "union U d;", "rp": "int (*d)[4];", "pv": "volatile int *d;",
    "mul": "int d, e;",
}
loops = {
    "w": "i = 0; while (i < n) { i++; acc += g[i & 3]; }",
    "dw": "i = 0; do { i++; acc += g[i & 3]; } while (i < n);",
    "f": "for (i = 0; i < n; i++) { acc += g[i & 3]; }",
}
outer_mode = {"param": None}
k = 0
for on, od in older.items():
    for pn, pd in pruned.items():
        for ln, lp in loops.items():
            for om in ("param", "blk"):
                if om == "param":
                    head = "int f(int n, char d)\n{\n    int i;\n    {\n        %s\n" % od
                    tail = "    }\n    return acc + i;\n}\n"
                else:
                    head = "int f(int n)\n{\n    int i;\n    int d = 5;\n    {\n        %s\n" % od
                    tail = "    }\n    return acc + i + d;\n}\n"
                body = "        {\n            %s\n            %s\n        }\n        acc += (int)sizeof(d);\n" % (pd, lp)
                src = ("struct S { int x; };\nunion U { int i; char c[4]; };\nint g[8];\nint garr[2][4];\nint acc;\n"
                       "int fnh(int v) { return v + 1; }\n" + head + body + tail +
                       "int main(void) { return f(3%s); }\n" % (", 1" if False else ""))
                if om == "param":
                    src = src.replace("f(3)", "f(3, 1)")
                if "d.x" not in src and on == "st":
                    pass
                with open(os.path.join(out, "q%04d.c" % k), "w") as fh:
                    fh.write(src)
                k += 1
print(k, "files")
