#!/usr/bin/env python3
"""ni.py OUTDIR : inline-callee family: caller outer `d`, caller hiders open at the call, callee with block
hiders of its own (eligible / pruned / none) and loops; call as statement or in an expression."""
import itertools
import os
import sys

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
PRELUDE = """struct S { int x; };
int g[8];
int acc;
"""
CALLEE_INNER = {
    "none": "",
    "st": "struct S d = { 1 };",
    "ptr": "int *d = g;",
    "pi": "int d;",
    "ps": "struct S d;",
    "ext": "extern int d;",
    "ui": "int d = 4;",
}
CALLEE_USE = {"none": "", "st": "acc += d.x;", "ptr": "acc += *d;", "pi": "", "ps": "", "ext": "", "ui": "acc += d;"}
CALLEE_FORMS = {
    # (function-level d?, shape)
    "blk2": "static int hh(int n)\n{\n    int k = 0;\n    {\n        %(O)s\n        {\n            %(I)s\n            %(L)s\n        }\n        %(OU)s\n    }\n    return k;\n}\n",
    "blk1": "static int hh(int n)\n{\n    int k = 0;\n    {\n        %(I)s\n        %(L)s\n        %(IU)s\n    }\n    return k;\n}\n",
    "fn": "static int hh(int n)\n{\n    int d = n;\n    int k = 0;\n    {\n        %(I)s\n        %(L)s\n        %(IU)s\n    }\n    return k + d;\n}\n",
    "flat": "static int hh(int n)\n{\n    int k = 0;\n    %(L)s\n    return k;\n}\n",
}
CALLER_NEW = {
    "none": "", "pi": "int d;", "ps": "struct S d;", "ui": "int d = 2;", "ext": "extern int d;",
    "st": "struct S d = { 3 };", "ptr": "int *d = g;", "reg": "register int d;",
}
CALLER_USE = {"none": "", "pi": "", "ps": "", "ui": "acc += d;", "ext": "", "st": "acc += d.x;",
              "ptr": "acc += *d;", "reg": ""}
CALLS = {"stmt": "hh(n);", "expr": "acc += hh(n);", "twice": "hh(n); acc += hh(n + 1);"}
LOOP = "while (k < n) { k++; acc += g[k & 3]; }"
LOOPF = "for (k = 0; k < n; k++) { acc += g[k & 3]; }"
n = 0
for form, cin, cout, new, old, call, outer, lp in itertools.product(
        CALLEE_FORMS, ["none", "st", "ptr", "pi", "ps", "ext", "ui"], ["st", "pi"], list(CALLER_NEW),
        ["none", "st", "ptr"], CALLS, ["param", "int"], ["w", "f"]):
    if form in ("flat", "fn") and cout != "st":
        continue
    if form in ("blk1", "flat") and cout != "st":
        continue
    if form == "flat" and cin != "none":
        continue
    callee = CALLEE_FORMS[form] % {
        "I": CALLEE_INNER[cin], "IU": CALLEE_USE[cin], "O": CALLEE_INNER[cout], "OU": CALLEE_USE[cout],
        "L": LOOP if lp == "w" else LOOPF}
    oldd = {"none": "", "st": "struct S d = { 8 };", "ptr": "int *d = g;"}[old]
    oldu = {"none": "", "st": "acc += d.x;", "ptr": "acc += *d;"}[old]
    sig = "int f(int n, char d)" if outer == "param" else "int f(int n)"
    odecl = "" if outer == "param" else "int d = 5;"
    src = (PRELUDE + callee + "%s\n{\n    %s\n    {\n        %s\n        {\n            %s\n            %s\n"
           "            %s\n        }\n        %s\n    }\n    return acc + d;\n}\n"
           % (sig, odecl, oldd, CALLER_NEW[new], CALLS[call], CALLER_USE[new], oldu) +
           "int main(void) { return f(3%s); }\n" % (", 1" if outer == "param" else ""))
    with open(os.path.join(out, "i%05d.c" % n), "w") as fh:
        fh.write(src)
    n += 1
print(n, "files")
