#!/usr/bin/env python3
"""mut2.py SRCDIR OUTDIR N SEED KIND : one mutation per output file.
KIND: dup   = duplicate a block-local declaration line right after itself (INVALID same-scope redeclaration)
      del   = delete one statement line (usually valid)
      syn   = drop a ';' or '{' or '}' or '(' (invalid syntax; diagnostics must be identical)
      swap  = replace one declared type keyword by another (valid or invalid)
      ren   = rename one identifier use to another pool name (valid or invalid)"""
import random, re, sys, os
src, out, n, seed, kind = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5]
os.makedirs(out, exist_ok=True)
rnd = random.Random(seed)
files = sorted(f for f in os.listdir(src) if f.endswith(".c"))
DECL = re.compile(r"^\s+(volatile |const |static |register )*(int|char|short|float|struct \w+|union \w+|enum \w+)\b[^(]*[;=]")
TYPES = ["int", "char", "short", "float", "volatile int", "const int", "static int", "int *", "struct S", "union U"]
made = 0
tries = 0
while made < n and tries < n * 20:
    tries += 1
    f = rnd.choice(files)
    lines = open(os.path.join(src, f)).read().split("\n")
    idx = [i for i, l in enumerate(lines) if l.startswith("        ") and l.strip().endswith(";")]
    if not idx:
        continue
    if kind == "dup":
        cand = [i for i in idx if DECL.match(lines[i]) and lines[i].startswith("    " * 2) and "(*" not in lines[i]]
        if not cand:
            continue
        i = rnd.choice(cand)
        lines.insert(i + 1, lines[i])
    elif kind == "del":
        i = rnd.choice(idx)
        del lines[i]
    elif kind == "syn":
        i = rnd.choice(idx)
        l = lines[i]
        pos = [m.start() for m in re.finditer(r"[;{}()]", l)]
        if not pos:
            continue
        p = rnd.choice(pos)
        lines[i] = l[:p] + l[p + 1:]
    elif kind == "swap":
        cand = [i for i in idx if DECL.match(lines[i])]
        if not cand:
            continue
        i = rnd.choice(cand)
        lines[i] = re.sub(r"\b(int|char|short|float)\b", lambda m: rnd.choice(TYPES), lines[i], count=1)
    elif kind == "ren":
        i = rnd.choice(idx)
        names = ["a", "b", "c", "d", "e"]
        toks = list(re.finditer(r"\b[a-e]\b", lines[i]))
        if not toks:
            continue
        m = rnd.choice(toks)
        lines[i] = lines[i][:m.start()] + rnd.choice(names) + lines[i][m.end():]
    else:
        raise SystemExit("bad kind")
    with open(os.path.join(out, "x%d_%04d.c" % (seed, made)), "w") as fh:
        fh.write("\n".join(lines))
    made += 1
print(made, "files")
