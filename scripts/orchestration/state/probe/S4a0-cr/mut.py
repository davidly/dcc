#!/usr/bin/env python3
"""mut.py SRCDIRS... -o OUTDIR -n PER_FILE -s SEED : mutate tag-defining lines of valid programs (invalid-program diagnostics hunt)."""
import random
import re
import sys
from pathlib import Path


def mutate(line, rnd, kind):
    m = re.search(r"\b(struct|union|enum)\b[^{;]*\{([^{}]*)\}", line)
    if not m:
        return None
    b0, b1 = m.span(2)
    body = m.group(2)
    kw = m.group(1)
    if kind == 0:  # drop final ;
        i = line.rfind(";")
        return line[:i] + line[i + 1:] if i >= 0 else None
    if kind == 1:  # duplicate first member / enumerator
        if kw == "enum":
            first = body.split(",")[0].split("=")[0].strip()
            return line[:b1] + ", " + first + " " + line[b1:]
        first = body.strip().split(";")[0].strip()
        return line[:b1] + " " + first + "; " + line[b1:]
    if kind == 2:  # drop closing brace of the body
        return line[:b1] + line[b1 + 1:]
    if kind == 3:  # ; -> ,
        return line[:b0] + body.replace(";", ",", 1) + line[b1:]
    if kind == 4:  # empty body
        return line[:b0] + " " + line[b1:]
    if kind == 5:  # huge enum value / bad width
        if kw == "enum":
            return line[:b1] + ", Big%d = 70000 " % rnd.randrange(1000) + line[b1:]
        return line[:b1] + " int w : 99; " + line[b1:]
    if kind == 6:  # unknown type
        if kw == "enum":
            return line[:b0] + body.replace(" ", " 1", 1) + line[b1:]
        return line[:b1] + " Foo qq; " + line[b1:]
    if kind == 7:  # duplicate whole line (same-scope redefinition)
        return line + "\n" + line
    if kind == 8:  # garbage token
        pos = rnd.randrange(b0, b1 + 1)
        return line[:pos] + rnd.choice([" @ ", " ) ", " ] ", " ; ", " , ", " = ", " 1 "]) + line[pos:]
    if kind == 9:  # remove a name after body
        return line[:m.end()] + re.sub(r"^\s*(\w+)", " ", line[m.end():], count=1)
    if kind == 10:  # incomplete struct local used
        return line + "\nstruct Incomp9 ic9; sink += 1;"
    if kind == 11:  # reuse of tag as other kind
        t = re.search(r"\b(struct|union|enum)\s+(\w+)\s*\{", line)
        if t:
            other = {"struct": "union", "union": "enum", "enum": "struct"}[t.group(1)]
            return line + "\n" + other + " " + t.group(2) + " { int q; } rr9;"
        return None
    if kind == 12:  # drop the opening brace
        return line[:b0 - 1] + line[b0:]
    if kind == 13:  # remove the semicolon at end of a member
        j = body.rfind(";")
        if j >= 0:
            return line[:b0 + j] + line[b0 + j + 1:]
        return None
    return None


def main():
    args = sys.argv[1:]
    out = Path(args[args.index("-o") + 1])
    per = int(args[args.index("-n") + 1])
    seed = int(args[args.index("-s") + 1])
    dirs = []
    skip = False
    for i, a in enumerate(args):
        if a in ("-o", "-n", "-s"):
            skip = True
            continue
        if skip:
            skip = False
            continue
        dirs.append(a)
    out.mkdir(parents=True, exist_ok=True)
    rnd = random.Random(seed)
    files = []
    for d in dirs:
        files += sorted(Path(d).glob("*.c"))
    k = 0
    for f in files:
        lines = f.read_text().split("\n")
        idx = [i for i, l in enumerate(lines) if re.search(r"\b(struct|union|enum)\b[^{;]*\{[^{}]*\}", l)]
        if not idx:
            continue
        for _ in range(per):
            li = rnd.choice(idx)
            kind = rnd.randrange(14)
            nl = mutate(lines[li], rnd, kind)
            if nl is None:
                continue
            new = lines[:li] + [nl] + lines[li + 1:]
            (out / ("m%05d.c" % k)).write_text("\n".join(new))
            k += 1
    print(k)


main()
