#!/usr/bin/env python3
"""nl.py OUTDIR : long hider names (28..63) with an older eligible hider and a newer pruned / used /
extern / register declaration of the same spelling open at the loop header."""
import os
import sys

out = sys.argv[1]
os.makedirs(out, exist_ok=True)


def nm(length):
    return ("a" * (length - 2)) + "_x"


OLDER = {
    "int": ("int %s = 5;", "acc += %s;"),
    "st": ("struct S %s = { 4 };", "acc += %s.x;"),
    "ptr": ("int *%s = g;", "acc += *%s;"),
    "sta": ("static int %s = 4;", "acc += %s;"),
    "for": (None, None),
}
NEWER = {
    "pi": ("int %s;", ""),
    "ps": ("struct S %s;", ""),
    "ext": ("extern int %s;", ""),
    "reg": ("register int %s;", ""),
    "ui": ("int %s = 7;", "acc += %s;"),
    "mul": ("int %s, e;", ""),
    "sta": ("static int %s;", "acc += %s;"),
}
OUTER = {"param": 1, "int": 2, "st": 3}
LOOPS = {
    "w": "i = 0; while (i < n) { i++; acc += g[i & 3]; }",
    "f": "for (i = 0; i < n; i++) { acc += g[i & 3]; }",
}
k = 0
for length in range(28, 64):
    name = nm(length)
    for on in OUTER:
        for hn, (hd, hu) in OLDER.items():
            for nn, (nd, nu) in NEWER.items():
                for ln, lp in LOOPS.items():
                    newer = nd % name
                    use = nu % name if nu else ""
                    inner = "{\n            %s\n            %s\n            %s\n        }" % (newer, lp, use)
                    if hn == "for":
                        mid = "for (int %s = 0; %s < 2; %s++) {\n        %s\n    }" % (name, name, name, inner)
                    else:
                        mid = "{\n        %s\n        %s\n        %s\n    }" % (hd % name, inner, hu % name)
                    if on == "param":
                        head = "int f(int n, char %s)\n{\n    int i;\n    %s\n    acc += %s;\n" % (name, mid, name)
                        call = "f(3, 1)"
                    elif on == "int":
                        head = "int f(int n)\n{\n    int i;\n    int %s = 1;\n    %s\n    acc += %s;\n" % (name, mid, name)
                        call = "f(3)"
                    else:
                        head = "int f(int n)\n{\n    int i;\n    struct S %s = { 9 };\n    %s\n    acc += %s.x;\n" % (name, mid, name)
                        call = "f(3)"
                    src = ("struct S { int x; };\nint g[8];\nint acc;\n" + head +
                           "    return acc + i;\n}\nint main(void) { return %s; }\n" % call)
                    with open(os.path.join(out, "l%05d.c" % k), "w") as fh:
                        fh.write(src)
                    k += 1
print(k, "files")
