#!/usr/bin/env python3
"""Random brace/elision shapes for struct grids: compare dcc (ntvcm) with clang.

usage: shapefuzz.py REPO SEED NBATCH [peep|nopeep]
"""
import os, random, re, subprocess, sys, shutil
from concurrent.futures import ThreadPoolExecutor

REPO, SEED, NB = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
MODE = sys.argv[4] if len(sys.argv) > 4 else "peep"
OUT = os.path.expanduser("~/dcc-plan/probe/finit1/fz")
os.makedirs(OUT, exist_ok=True)

HEADER = """#include <stdio.h>
struct P1 { short a; };
struct P2 { short a, b; };
struct W1 { short pre; struct P1 p%s; short post; };
struct W2 { short pre; struct P2 p%s; short post; };
static void d(const char *n, const void *p, int c)
{
    const short *q = p; int i;
    printf("%%s:", n);
    for (i = 0; i < c; ++i) printf(" %%d", (int)q[i]);
    printf("\\n");
}
"""


def gen_items(rng, depth, ctr):
    items = []
    for _ in range(rng.randint(1, 4)):
        if depth < 3 and rng.random() < 0.4:
            items.append("{" + ", ".join(gen_items(rng, depth + 1, ctr)) + "}")
        else:
            ctr[0] += 1
            items.append(str(ctr[0]))
    return items


def gen_shape(rng, idx):
    kind = rng.choice(["g", "g", "s", "m", "m", "xg", "xs", "xl", "xl", "xu"])
    ty = rng.choice(["P1", "P2"])
    nd = rng.choice([2, 2, 3])
    dims = "".join("[%d]" % rng.randint(1, 3) for _ in range(nd))
    ctr = [0]
    init = "{" + ", ".join(gen_items(rng, 0, ctr)) + "}"
    name = "v%d" % idx
    if kind[0] == "x":
        if kind == "xu":
            dims = "[]" + dims[dims.index("]") + 1:]
        decl = "short %s%s = %s;" % (name, dims, init)
        if kind == "xg":
            return ("g", decl, name, "&%s" % name, "sizeof %s" % name)
        if kind == "xs":
            return ("s", "static " + decl, name, "&%s" % name, "sizeof %s" % name)
        return ("l", decl, name, "&%s" % name, "sizeof %s" % name)
    if kind == "g":
        return ("g", "struct %s %s%s = %s;" % (ty, name, dims, init), name, "&%s" % name, "sizeof %s" % name)
    if kind == "s":
        return ("s", "static struct %s %s%s = %s;" % (ty, name, dims, init), name, "&%s" % name, "sizeof %s" % name)
    # member grid: local struct W holding the grid (file scope member is "g")
    w = "W1" if ty == "P1" else "W2"
    wd = dims
    inner = init
    decl = "struct %s %s = { 100, %s, 200 };" % (w, name, inner)
    return ("m", decl, name, "&%s" % name, "sizeof %s" % name, wd)


def build(shapes):
    """shapes: list of tuples; returns program text, and line of each shape."""
    dims_used = {}
    glob, body = [], []
    # W types need a dims suffix; give each W shape its own struct type
    types = []
    lines = []
    for i, sh in enumerate(shapes):
        kind = sh[0]
        if kind == "m":
            ty = "P1" if sh[1].startswith("struct W1") else "P2"
            types.append("struct W%s_%d { short pre; struct %s p%s; short post; };" % (ty[1], i, ty, sh[5]))
            decl = sh[1].replace("struct W1 ", "struct W1_%d " % i).replace("struct W2 ", "struct W2_%d " % i)
            body.append((i, "    " + decl))
        elif kind in ("s", "l"):
            body.append((i, "    " + sh[1]))
        else:
            glob.append((i, sh[1]))
        lines.append(None)
    text = []
    owner = {}
    cur = [0]

    def add(t, i=None):
        text.append(t)
        cur[0] += t.count("\n") + 1
        if i is not None:
            owner[cur[0]] = i

    add("#include <stdio.h>\nstruct P1 { short a; };\nstruct P2 { short a, b; };")
    for t in types:
        add(t)
    add("static void d(const char *n, const void *p, int c)\n{\n    const short *q = p; int i;\n"
        "    printf(\"%s:\", n);\n    for (i = 0; i < c; ++i) printf(\" %d\", (int)q[i]);\n    printf(\"\\n\");\n}")
    for i, g in glob:
        add(g, i)
    add("int main(void)\n{")
    for i, b in body:
        add(b, i)
    for i, sh in enumerate(shapes):
        add("    d(\"%s\", %s, (int)(%s / 2));" % (sh[2], sh[3], sh[4]))
    add("    return 0;\n}")
    return "\n".join(text) + "\n", owner


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


CLANG = ["clang", "-std=gnu99", "-Werror=excess-initializers", "-Werror=many-braces-around-scalar-init",
         "-fsigned-char"]


def bad_lines(output, path):
    return {int(m.group(1)) for m in re.finditer(re.escape(os.path.basename(path)) + r":(\d+):\d*:? ?(?:error)", output)} | \
           {int(m.group(1)) for m in re.finditer(r":(\d+): error", output)}


def one_batch(bi):
    rng = random.Random(SEED * 100000 + bi)
    shapes = [gen_shape(rng, i) for i in range(24)]
    name = "fz%03d" % (bi % 1000)
    path = os.path.join(OUT, name + ".c")
    rejected = 0
    clang_dropped = 0
    for _ in range(40):
        text, owner = build(shapes)
        with open(path, "w") as f:
            f.write(text)
        r = run(CLANG + ["-fsyntax-only", path])
        if r.returncode == 0:
            break
        bl = bad_lines(r.stderr, path)
        drop = {owner[l] for l in bl if l in owner}
        if not drop:
            return bi, "clang-unparsed", r.stderr[:300], 0, 0, 0
        shapes = [s for i, s in enumerate(shapes) if i not in drop]
        clang_dropped += len(drop)
        if not shapes:
            return bi, "empty", "", 0, clang_dropped, 0
    kept_before = len(shapes)
    sh_all = shapes
    work = os.path.join(OUT, "w-" + name)
    for _ in range(40):
        text, owner = build(shapes)
        with open(path, "w") as f:
            f.write(text)
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        r = run(["./dccmake", "dcc-input=" + path, "dcc-output=T", "dcc-build-dir=" + work + "/b",
                 "dcc-peep=" + ("true" if MODE == "peep" else "false"), "dcc-stack-check=false",
                 "dcc-stack-bytes=4096", "dcc-floatio=true", "dcc-flongio=true", "ntvcm-tool=ntvcm"], cwd=REPO)
        if r.returncode == 0:
            break
        log = r.stdout + r.stderr
        bl = {int(m.group(1)) for m in re.finditer(r"\.c:(\d+): error", log)}
        drop = {owner[l] for l in bl if l in owner}
        if not drop:
            return bi, "dcc-fail", log[-400:], 0, clang_dropped, 0
        shapes = [s for i, s in enumerate(shapes) if i not in drop]
        rejected += len(drop)
        with open(os.path.join(OUT, "rejected.txt"), "a") as rf:
            for i in sorted(drop):
                rf.write(str(sh_all[i][1]) + "  // " + (sh_all[i][5] if len(sh_all[i]) > 5 else "") + " " + log.splitlines()[0][-80:] + "\n")
            sh_all = shapes
        if not shapes:
            return bi, "ok", "", 0, clang_dropped, rejected
    else:
        return bi, "dcc-loop", "", 0, clang_dropped, rejected
    host = os.path.join(work, "host")
    r = run(["clang", "-std=gnu99", "-w", "-fsigned-char", path, "-o", host])
    exp = run([host]).stdout
    act = run(["ntvcm", "-s:0", "T.COM"], cwd=work + "/b").stdout.replace("\r", "")
    shutil.copy(path, path + ".keep") if exp != act else None
    if exp != act:
        el, al = exp.splitlines(), act.splitlines()
        bad = [(e, a) for e, a in zip(el, al) if e != a]
        return bi, "MISMATCH", "\n".join("want %s\n got %s" % x for x in bad[:3]) + " file=" + path + ".keep", len(shapes), clang_dropped, rejected
    shutil.rmtree(work, ignore_errors=True)
    return bi, "ok", "", len(shapes), clang_dropped, rejected


def main():
    total = acc = rej = cd = 0
    bad = 0
    with ThreadPoolExecutor(max_workers=8) as ex:
        for bi, status, note, n, cdrop, rj in ex.map(one_batch, range(NB)):
            total += 24
            acc += n
            rej += rj
            cd += cdrop
            if status != "ok":
                bad += 1
                print("batch %d: %s %s" % (bi, status, note))
    print("shapes generated %d, clang-invalid %d, dcc-rejected %d, compared %d, bad batches %d" % (total, cd, rej, acc, bad))


main()
