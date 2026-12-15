#!/usr/bin/env python3
"""nr.py OUTDIR MODE COUNT SEED : programs for the changed ast_bound_hider rule (newest same-spelling object
record is THE hider; an invisible one stays on M1).

MODE sweep : every general NEW kind x every position x older hider x loop x outer (COUNT/SEED ignored)
MODE fi    : for-init kinds at the closed (forcl) and open (forin) positions x older x loop x outer
MODE rnd   : COUNT random programs: nesting, labels, switch, inline callee, mid hider, two newer declarations
The merged outer object is spelled `d` (a parameter or a function-level local); no loop body mentions `d`.
Writes OUTDIR/n%05d.c and OUTDIR/man.txt (name, tags, valid)."""
import os
import random
import sys

PRELUDE = """struct S { int x; };
union U { int i; char c[4]; };
int g[8];
int garr[2][4];
int acc;
int fnh(int v) { return v + 1; }
"""

# key, declaration, use (placed at the end of the declaring scope), forok
KINDS = [
    # pruned: unused and uninitialised
    ("pi", "int d;", ""), ("pp", "int *d;", ""), ("pa", "int d[4];", ""), ("pf", "float d;", ""),
    ("ps", "struct S d;", ""), ("pv", "volatile int d;", ""), ("pc", "const int d;", ""),
    ("pch", "char d;", ""), ("pu", "union U d;", ""), ("pfp", "int (*d)(int);", ""),
    ("prp", "int (*d)[4];", ""), ("ppv", "volatile int *d;", ""), ("pm1", "int d, e;", ""),
    ("pm2", "int e, d;", ""), ("pm3", "int *e, d[2];", ""), ("preg", "register int d;", ""),
    ("pext", "extern int d;", ""), ("pexta", "extern int d[];", ""), ("pextf", "extern int (*d)(int);", ""),
    ("plong", "long d;", ""), ("psta", "static int d;", ""),
    # used or initialised: not pruned
    ("ui", "int d = 1;", "acc += d;"), ("ui2", "int d;", "d = 2; acc += d;"),
    ("ur", "register int d = 2;", "acc += d;"), ("ur2", "register int d;", "d = 1; acc += d;"),
    ("usta", "static int d = 3;", "acc += d;"), ("ustb", "static int d;", "acc += d;"),
    ("uext", "extern int d;", "acc += d;"), ("uexta", "extern int d[];", "acc += d[1];"),
    ("up", "int *d = g;", "acc += *d;"), ("us", "struct S d = { 1 };", "acc += d.x;"),
    ("uf", "float d = 1;", "acc += (int)d;"), ("uv", "volatile int d = 1;", "acc += d;"),
    ("uc", "const int d = 1;", "acc += d;"), ("uvla", "int d[n];", "d[0] = 1; acc += d[0];"),
    ("ua", "int d[4] = { 1, 2, 3, 4 };", "acc += d[1];"),
    ("um1", "int d, e = 1;", "acc += e;"), ("um2", "int d = 1, e;", "acc += d;"),
    ("um3", "int e = 1, d;", "d = 3; acc += d + e;"), ("ufp", "int (*d)(int) = fnh;", "acc += d(1);"),
    ("urp", "int (*d)[4] = garr;", "acc += (*d)[1];"), ("upv", "volatile int *d = g;", "acc += *d;"),
    # not objects, or spans the bind gives up on
    ("nfn", "int d(int);", ""), ("ntd", "typedef int d;", ""), ("nen", "enum { d = 1 };", ""),
    ("ntag", "struct d { int q; };", ""), ("ntagu", "union d { int q; };", ""),
    ("netag", "enum d { E_d = 1 };", ""), ("nanon", "struct { int q; } d;", ""),
    ("nanon2", "struct { int q; } d = { 1 };", "acc += d.q;"), ("ntds", "typedef struct { int q; } d;", ""),
    ("ntdm", "typedef int T_; int d;", ""), ("ntdm2", "int d; typedef int T_;", ""),
    ("nsa", "_Static_assert(1, \"x\"); int d;", ""),
]
KIND = {k[0]: k for k in KINDS}

FIKINDS = [
    ("fi_i", "int d = 0", "acc += d;"), ("fi_pi", "int d", ""), ("fi_p", "int *d = g", "acc += *d;"),
    ("fi_pp", "int *d", ""), ("fi_s", "struct S d = { 1 }", "acc += d.x;"), ("fi_ps", "struct S d", ""),
    ("fi_f", "float d = 0", "acc += (int)d;"), ("fi_pf", "float d", ""),
    ("fi_r", "register int d = 0", "acc += d;"), ("fi_pr", "register int d", ""),
    ("fi_m", "int d = 0, e = 1", "acc += d + e;"), ("fi_pm", "int d, e", ""),
    ("fi_pm2", "int e = 0, d", "acc += e;"), ("fi_pc", "char d", ""), ("fi_pv", "volatile int d", ""),
    ("fi_pa", "int d[3]", ""), ("fi_a", "int d[3] = { 1, 2, 3 }", "acc += d[1];"),
]
FIKIND = {k[0]: k for k in FIKINDS}

OLDER = {
    "none": ("", ""),
    "st": ("struct S d = { 8 };", "acc += d.x;"),
    "ptr": ("int *d = g;", "acc += *d;"),
    "int": ("int d = 3;", "acc += d;"),
    "arr": ("int d[4] = { 1, 2, 3, 4 };", "acc += d[1];"),
    "vla": ("int d[n];", "d[0] = 1; acc += d[0];"),
    "sta": ("static int d = 3;", "acc += d;"),
    "flt": ("float d = 2.5f;", "acc += (int)d;"),
    "vol": ("volatile int d = 3;", "acc += d;"),
    "un": ("union U d;", "d.i = 1; acc += d.i;"),
    "fp": ("int (*d)(int) = fnh;", "acc += d(1);"),
    "rp": ("int (*d)[4] = garr;", "acc += (*d)[1];"),
    "pv": ("volatile int *d = g;", "acc += *d;"),
    "anon": ("struct { int q; } d = { 1 };", "acc += d.q;"),
}
OUTER = {
    "param": ("char d", "", "acc += d;"),
    "int": ("", "int d = 5;", "acc += d;"),
    "ptr": ("", "int *d = g;", "acc += *d;"),
    "arr": ("", "int d[3] = { 1, 2, 3 };", "acc += d[1];"),
    "st": ("", "struct S d = { 5 };", "acc += d.x;"),
    "flt": ("", "float d = 1.5f;", "acc += (int)d;"),
}
LOOPS = {
    "w": "i = 0; while (i < n) { i++; acc += g[i & 3]; }",
    "dw": "i = 0; do { i++; acc += g[i & 3]; } while (i < n);",
    "f": "for (i = 0; i < n; i++) { acc += g[i & 3]; }",
    "fc": "for (i = 0; i < 3; i++) { acc += g[i & 3]; }",
    "fw": "for (i = 0; i < n; i++) { int k = 0; while (k < i) { k++; acc += k; } }",
}
GEN_POS = ["Z", "A_pre", "B_pre", "B_post", "A_post", "sib", "sibA", "ifb", "ifelse", "A0", "ni"]
FI_POS = ["forcl", "forin"]
INLINE = ("static int hh(int n)\n{\n    int d = n;\n    int j = 0;\n    while (j < n) { j++; d += g[j & 3]; }\n"
          "    return d;\n}\n")
# file-scope names spelled like the hider
FS_DECL = {"enum": "enum { d = 3 };\n", "typedef": "typedef int d;\n", "fn": "int d(int v);\n",
           "static": "static int d = 4;\n", "arr": "int d[4];\n", "tag": "struct d { int q; };\n"}


def scope_of(pos, bform):
    if pos in ("B_pre", "B_post"):
        return "B" if bform != "none" else "A"
    if pos in ("A_pre", "A_post"):
        return "A"
    return pos


def build(cfg):
    """cfg: dict(outer, older, loop, bform, nest, lab, inl, mid, news=[(kind, pos), ...])"""
    slots = {k: [] for k in ("Z_pre", "A0_mid", "A_pre", "A_sib", "B_pre", "B_post", "A_post", "A_sibA",
                             "ni_pre")}
    tails = {"Z": [], "A0": [], "A": [], "B": []}
    loop = LOOPS[cfg["loop"]]
    pre_loop = ""
    valid = True
    seen = set()
    if cfg["older"] != "none":
        seen.add("A0")
    if cfg["mid"]:
        seen.add("Z")
    forin = None
    for kind, pos in cfg["news"]:
        sc = scope_of(pos, cfg["bform"])
        if pos in ("forin", "forcl"):
            _, fid, fuse = FIKIND[kind]
        else:
            _, decl, use = KIND[kind]
        if sc in seen and sc in ("Z", "A0", "A", "B"):
            valid = False
        seen.add(sc)
        if pos == "forin":
            forin = FIKIND[kind]
        elif pos == "forcl":
            slots["A_sib"].append("for (%s; i < 2; i++) { %s acc += 1; }" % (fid, fuse))
        elif pos == "Z":
            slots["Z_pre"].append(decl)
            tails["Z"].append(use)
        elif pos == "A0":
            slots["A0_mid"].append(decl)
            tails["A0"].append(use)
        elif pos == "A_pre":
            slots["A_pre"].append(decl)
            tails["A"].append(use)
        elif pos == "A_post":
            slots["A_post"].append(decl)
            tails["A"].append(use)
        elif pos == "B_pre":
            slots["B_pre"].append(decl)
            tails["B"].append(use)
        elif pos == "B_post":
            slots["B_post"].append(decl)
            tails["B"].append(use)
        elif pos == "sib":
            slots["A_sib"].append("{ %s %s }" % (decl, use))
        elif pos == "sibA":
            slots["A_sibA"].append("{ %s %s }" % (decl, use))
        elif pos == "ifb":
            slots["A_sib"].append("if (n) { %s %s }" % (decl, use))
        elif pos == "ifelse":
            slots["A_sib"].append("if (n > 99) { acc++; } else { %s %s }" % (decl, use))
        elif pos == "ni":
            slots["ni_pre"].append("{ %s %s }" % (decl, use))
    if forin is not None:
        loop = "for (%s; i < n; i++) { acc += g[i & 3]; %s }" % (forin[1], forin[2])
    nest = cfg["nest"] or bool(slots["ni_pre"])
    if nest:
        loop = "j = 0; while (j < n) { j++; %s %s }" % (" ".join(slots["ni_pre"]), loop)
    odecl_p, odecl_l, ouse = OUTER[cfg["outer"]]
    if "n" == "":
        pass
    lines = []
    lines.append(PRELUDE)
    if cfg["inl"]:
        lines.append(INLINE)
    if cfg["gd"]:
        lines.append(FS_DECL[cfg["gd"]] if isinstance(cfg["gd"], str) else "int d;\n")
    sig = "int f(int n%s)" % ((", " + odecl_p) if odecl_p else "")
    lines.append(sig + "\n{\n    int i, j;\n")
    if odecl_l:
        lines.append("    " + odecl_l + "\n")
    inl_call = "acc += hh(n);" if cfg["inl"] else ""
    lines.append("    i = j = 0;\n    {\n")
    for s in slots["Z_pre"]:
        lines.append("        " + s + "\n")
    if cfg["mid"]:
        lines.append("        " + OLDER[cfg["mid"]][0] + "\n")
    lines.append("        {\n")
    lines.append("            " + OLDER[cfg["older"]][0] + "\n")
    for s in slots["A0_mid"]:
        lines.append("            " + s + "\n")
    lines.append("            {\n")
    for s in slots["A_pre"] + slots["A_sib"]:
        lines.append("                " + s + "\n")
    labpre = labpost = ""
    if cfg["lab"] == "fwd":
        labpre = "goto LB1; acc++; LB1: ;"
    elif cfg["lab"] == "back":
        labpre = "LB0: ;"
        labpost = "if (acc > 1000) goto LB0;"
    body = []
    body += slots["B_pre"]
    if cfg["inl"] == "pre":
        body.append(inl_call)
    if labpre:
        body.append(labpre)
    body.append(loop)
    if cfg["inl"] == "post":
        body.append(inl_call)
    body += slots["B_post"]
    body += [t for t in tails["B"] if t]
    if labpost:
        body.append(labpost)
    if cfg["bform"] == "blk":
        lines.append("                {\n")
        for s in body:
            lines.append("                    " + s + "\n")
        lines.append("                }\n")
    elif cfg["bform"] == "sw":
        lines.append("                switch (n) {\n                case 0: ;\n")
        for s in body:
            lines.append("                    " + s + "\n")
        lines.append("                    break;\n                default: break;\n                }\n")
    else:
        for s in body:
            lines.append("                " + s + "\n")
    for s in slots["A_post"] + slots["A_sibA"]:
        lines.append("                " + s + "\n")
    for t in tails["A"]:
        if t:
            lines.append("                " + t + "\n")
    lines.append("            }\n")
    for t in tails["A0"]:
        if t:
            lines.append("            " + t + "\n")
    lines.append("            " + OLDER[cfg["older"]][1] + "\n")
    lines.append("        }\n")
    if cfg["mid"]:
        lines.append("        " + OLDER[cfg["mid"]][1] + "\n")
    for t in tails["Z"]:
        if t:
            lines.append("        " + t + "\n")
    lines.append("    }\n")
    lines.append("    " + ouse + "\n")
    lines.append("    return acc + i + j;\n}\n")
    call = "f(3%s)" % (", 1" if odecl_p else "")
    lines.append("int main(void) { return %s; }\n" % call)
    return "".join(lines), valid


def base(**kw):
    c = dict(outer="param", older="st", loop="w", bform="blk", nest=False, lab=None, inl=None, mid=None,
             gd=False, news=[])
    c.update(kw)
    return c


def configs(mode, count, seed):
    if mode == "sweep":
        for older in ("st", "ptr", "int", "none"):
            for outer in ("param", "int"):
                for loop in ("w", "f"):
                    for pos in GEN_POS:
                        for k in KINDS:
                            yield base(older=older, outer=outer, loop=loop, news=[(k[0], pos)],
                                       gd=(k[0] in ("uext", "pext") and older == "st"))
    elif mode == "pair":
        for older in ("st", "none"):
            for a in KINDS:
                for b in KINDS:
                    yield base(older=older, outer="param", loop="w", news=[(a[0], "B_pre"), (b[0], "B_pre")],
                               gd=(a[0] in ("uext", "pext") or b[0] in ("uext", "pext")))
    elif mode == "fi":
        for older in ("st", "ptr", "int", "arr", "none"):
            for outer in ("param", "int"):
                for loop in ("w", "f"):
                    for pos in FI_POS:
                        for k in FIKINDS:
                            if pos == "forin":
                                yield base(older=older, outer=outer, loop="f", news=[(k[0], pos)])
                            else:
                                yield base(older=older, outer=outer, loop=loop, news=[(k[0], pos)])
    else:
        rnd = random.Random(seed)
        pool2 = ["pi", "ui", "us", "pext", "pp", "pm1", "nfn", "ntag", "ui2", "ps", "preg", "nanon", "ntd"]
        for _ in range(count):
            older = rnd.choice(list(OLDER))
            outer = rnd.choice(list(OUTER))
            loop = rnd.choice(list(LOOPS))
            bform = rnd.choice(["blk", "blk", "blk", "none", "sw"])
            news = []
            for idx in range(rnd.choice([1, 1, 2, 2, 3])):
                if rnd.random() < 0.12:
                    pos = rnd.choice(FI_POS)
                    k = rnd.choice(FIKINDS)[0]
                else:
                    pos = rnd.choice(GEN_POS)
                    k = rnd.choice(KINDS)[0] if idx == 0 or rnd.random() < 0.4 else rnd.choice(pool2)
                if pos == "forin" and any(p == "forin" for _, p in news):
                    continue
                news.append((k, pos))
            cfg = base(older=older, outer=outer, loop=loop, bform=bform,
                       nest=rnd.random() < 0.15, lab=rnd.choice([None, None, None, "fwd", "back"]),
                       inl=rnd.choice([None, None, None, None, "pre", "post"]),
                       mid=rnd.choice([None, None, None, "st", "ptr", "int", "arr"]),
                       gd=rnd.choice([False, False, True, "enum", "typedef", "fn", "static", "arr", "tag"]),
                       news=news)
            tries = 0
            while not build(cfg)[1] and tries < 20 and rnd.random() < 0.9:
                tries += 1
                cfg["news"] = [(k, p if p not in ("A0", "Z") or rnd.random() < 0.3 else rnd.choice(["A_pre", "B_pre", "B_post", "A_post", "sib", "sibA", "ifb", "ifelse"]))
                               for k, p in cfg["news"]]
                if len(set(scope_of(p, cfg["bform"]) for _, p in cfg["news"])) < len(cfg["news"]):
                    cfg["news"] = cfg["news"][:1]
            yield cfg


def main():
    out, mode = sys.argv[1], sys.argv[2]
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    os.makedirs(out, exist_ok=True)
    nvalid = 0
    k = 0
    with open(os.path.join(out, "man.txt"), "w") as man:
        for cfg in configs(mode, count, seed):
            if cfg["loop"] in ("fw",) and cfg["nest"]:
                pass
            src, valid = build(cfg)
            name = "n%05d.c" % k
            with open(os.path.join(out, name), "w") as fh:
                fh.write(src)
            man.write("%s valid=%d older=%s outer=%s loop=%s bform=%s nest=%d lab=%s inl=%s mid=%s news=%s\n" % (
                name, valid, cfg["older"], cfg["outer"], cfg["loop"], cfg["bform"], cfg["nest"], cfg["lab"],
                cfg["inl"], cfg["mid"], ",".join("%s@%s" % x for x in cfg["news"])))
            nvalid += valid
            k += 1
    print(out, k, "programs,", nvalid, "same-scope-valid")


if __name__ == "__main__":
    main()
