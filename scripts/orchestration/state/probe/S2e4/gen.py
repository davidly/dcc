#!/usr/bin/env python3
"""gen.py <outdir> <first-seed> <count> [invalid]

Random array/VLA identity programs for S2e4 (uncommitted scratch). One spelling (x or a) is declared in an outer
scope and again in a nested block/for-init/loop/goto context; every kind of the pair hides or is hidden by the other.
Every program is meant to compile (BAD ones are compared with the parent anyway); `invalid` writes the misuse shapes."""
import os, random, sys

SP = "x"
def S(t): return t.replace("@", SP)

# kind: (decl-lines, [use-lines]), the declaration must be valid at function and block scope
def k_int(r):
    return (["int @ = 3;"], ["r += @;", "@ = @ + 1; r += @;", "r += (int)sizeof(@);", "@++; r += @;"])
def k_uchar(r):
    return (["unsigned char @ = 200;"], ["r += @;", "@ += 100; r += @;"])
def k_long(r):
    return (["long @ = 100000L;"], ["r += (int)(@ / 1000L);", "@ += 5L; r += (int)@ % 100;"])
def k_ptr(r):
    return (["int *@ = &g;"], ["r += *@;", "@ = &r; r += *@;", "r += (int)sizeof(@);", "r += @ != 0;"])
def k_sptr(r):
    return (["struct S *@ = &sg;"], ["r += @->a;", "r += @->x;", "@->x += 1;"])
def k_struct(r):
    return (["struct S @ = {1, 2};"], ["r += @.a;", "r += @.x;", "@.a += 2; r += @.a;", "r += (int)sizeof(@);"])
def k_static(r):
    return (["static int @ = 4;"], ["r += @;", "@ += 1; r += @;"])
def k_register(r):
    return (["register int @ = 2;"], ["r += @;", "@ += 3; r += @;"])
def k_enum(r):
    return (["enum { @ = 5 };"], ["r += @;", "r += @ * 2;"])
def k_float(r):
    return (["float @ = 1.5f;"], ["r += (int)@;", "@ += 1.0f; r += (int)@;"])

def arr_kind(elt, dims, init, name_len):
    # elt: (ctype, store(e,k), load(e), is_struct)
    ctype, store, load = elt
    dimstr = "".join("[%s]" % d for d in dims)
    decl = "%s @%s%s;" % (ctype, dimstr, init)
    return decl, ctype, store, load

ELTS = {
    "int": ("int", "{e} = {k}", "{e}"),
    "char": ("char", "{e} = {k}", "{e}"),
    "uchar": ("unsigned char", "{e} = {k}", "{e}"),
    "short": ("short", "{e} = {k}", "{e}"),
    "long": ("long", "{e} = {k}", "(int){e}"),
    "float": ("float", "{e} = (float){k} + 0.5f", "(int){e}"),
    "struct": ("struct S", "{e}.a = {k}", "{e}.a + {e}.x"),
    "ptr": ("int *", "{e} = &g", "*{e}"),
    "cptr": ("char *", "{e} = \"q\"", "{e}[0] - 112"),
}

def k_array(rng, vla=False, nd=1):
    en = rng.choice(list(ELTS))
    ctype, store, load = ELTS[en]
    if vla:
        dims = ["n"] if nd == 1 else ["n", "3"]
    else:
        dims = ["3"] if nd == 1 else ["2", "3"]
    init = ""
    if not vla and rng.random() < 0.4:
        if en in ("int", "short", "long", "char", "uchar") and nd == 1:
            init = rng.choice([" = {1, 2, 3}", " = {1}", " = {0}"])
        elif en in ("char",) and nd == 1:
            init = ' = "ab"'
    decl = "%s @%s%s;" % (ctype, "".join("[%s]" % d for d in dims), init)
    if init == ' = "ab"':
        decl = "char @[] = \"ab\";"
    uses = []
    if nd == 1:
        e = "@[i]"
        uses.append("for (i = 0; i < 2; i++) { %s; }" % store.format(e=e, k="i + 1"))
        uses.append("for (i = 0; i < 2; i++) r += %s;" % load.format(e=e))
        uses.append("%s; r += %s;" % (store.format(e="@[1]", k="2"), load.format(e="@[1]")))
        uses.append("r += (&@[1] != &@[0]);")
        uses.append("r += (int)sizeof(@);")
        uses.append("r += (int)(sizeof @ / sizeof @[0]);")
        uses.append("r += (int)sizeof(@[0]);")
        uses.append("r += @ != 0;")
        uses.append("r += %s;" % load.format(e="(*@)"))
        uses.append("r += %s;" % load.format(e="*(@ + 1)"))
        if en == "int":
            uses.append("r += use(@, 2);")
            uses.append("r += *@;")
        if en == "struct":
            uses.append("r += @[1].x;")
            uses.append("r += @[0].a;")
            uses.append("@[1].x = 4; r += @[1].x;")
    else:
        e = "@[i][j]"
        uses.append("for (i = 0; i < 2; i++) for (j = 0; j < 3; j++) { %s; }" % store.format(e=e, k="i + j"))
        uses.append("for (i = 0; i < 2; i++) for (j = 0; j < 3; j++) r += %s;" % load.format(e=e))
        uses.append("r += (int)sizeof(@);")
        uses.append("r += (int)sizeof(@[0]);")
        uses.append("r += (int)(sizeof @ / sizeof @[0]);")
        uses.append("r += @[1] != @[0];")
        uses.append("%s; r += %s;" % (store.format(e="@[1][2]", k="3"), load.format(e="@[1][2]")))
        if en == "struct":
            uses.append("r += @[1][2].x;")
    return ([decl], uses)

def k_typedef_arr(rng):
    return (["T3 @;"], ["for (i = 0; i < 2; i++) @[i] = i;", "r += @[1] + (int)sizeof(@);"])
def k_rowptr(rng):
    return (["int (*@)[3] = ra;"], ["r += @[1][2];", "r += (int)sizeof(*@);"])

def kinds(rng, inner):
    r = rng.random()
    if r < 0.45:
        return k_array(rng, vla=False, nd=1 if rng.random() < 0.75 else 2)
    if r < 0.62:
        return k_array(rng, vla=True, nd=1 if rng.random() < 0.7 else 2)
    if r < 0.66:
        return k_typedef_arr(rng)
    if r < 0.68:
        return k_rowptr(rng)
    return rng.choice([k_int, k_uchar, k_long, k_ptr, k_sptr, k_struct, k_static, k_register, k_enum, k_float])(rng)

def outer_kinds(rng):
    r = rng.random()
    if r < 0.3:
        return kinds(rng, False)
    if r < 0.4:
        return ([], ["r += @;"], "param_int")
    if r < 0.46:
        return ([], ["r += @[0];"], "param_ptr")
    if r < 0.52:
        return ([], ["r += @;"], "global_int")
    if r < 0.56:
        return ([], ["r += @;"], "extern_int")
    return kinds(rng, False)

def indent(lines, pad):
    return "".join(pad + l + "\n" for l in lines)

def gen(seed):
    rng = random.Random(seed)
    global SP
    SP = rng.choice(["x", "x", "a"])
    o = outer_kinds(rng)
    outer_decl, outer_use = o[0], o[1]
    param = None
    glob = ""
    if len(o) == 3:
        mode = o[2]
        if mode == "param_int": param = ", int @"
        elif mode == "param_ptr": param = ", int *@"
        elif mode == "global_int": glob = "int @ = 9;\n"
        elif mode == "extern_int": glob = "extern int @;\nint @ = 8;\n"
    inner_decl, inner_use = kinds(rng, True)
    # outer kinds with a static/enum declared at function scope are fine as-is
    nuse = rng.randint(2, 5)
    iuse = rng.sample(inner_use, min(nuse, len(inner_use)))
    ouse = rng.sample(outer_use, min(2, len(outer_use)))
    before = rng.sample(outer_use, min(1, len(outer_use)))
    ctx = rng.choice(["bare", "bare", "if", "for", "while", "goto", "label", "forinit", "two", "switch", "loopvla", "after"])
    body = []
    pad = "        "
    if ctx == "forinit" and not (inner_decl[0].startswith(("int ", "char ", "short ", "long ", "unsigned ", "float ", "struct ", "T3"))):
        ctx = "bare"
    if ctx == "forinit" and "static" in inner_decl[0] or ctx == "forinit" and "enum" in inner_decl[0]:
        ctx = "bare"
    if ctx == "forinit" and ("[" in inner_decl[0]) and "n]" in inner_decl[0]:
        ctx = "bare"
    idecl = inner_decl
    iu = iuse
    if ctx == "bare":
        body = ["{"] + before + idecl + iu + ["}"]
    elif ctx == "if":
        body = ["if (n) {"] + before + idecl + iu + ["}"]
    elif ctx == "for":
        body = ["for (k = 0; k < 2; k++) {"] + before + idecl + iu + ["if (k) continue;", "r += 1;", "}"]
    elif ctx == "while":
        body = ["k = 0;", "while (k < 3) {"] + before + idecl + iu + ["k++;", "if (k == 2) break;", "}"]
    elif ctx == "goto":
        body = ["k = 0;", "again:", "{"] + before + idecl + iu + ["if (k++ < 1) goto again;", "}"]
    elif ctx == "label":
        body = ["k = 0;", "{"] + before + idecl + ["lab:"] + iu + ["if (k++ < 1) goto lab;", "}"]
    elif ctx == "forinit":
        d = idecl[0]
        body = ["for (%s k = 0; k < 2; k++) {" % d.replace(";", ",", 1) if False else "for (%s" % d] + ["k = 0; k < 2; k++) {"] + before + iu + ["}"]
        body = ["for (" + d + " k < 2; k++) {"] + before + iu + ["}"]
    elif ctx == "two":
        i2, u2 = kinds(rng, True)
        body = ["{"] + before + idecl + iu + ["{"] + i2 + rng.sample(u2, min(2, len(u2))) + ["}"] + iu[:1] + ["}"]
    elif ctx == "switch":
        body = ["switch (n) {", "case 4:", "{"] + before + idecl + iu + ["}", "break;", "default:", "r += 1;", "}"]
    elif ctx == "loopvla":
        body = ["for (k = 0; k < 3; k++) {"] + before + idecl + iu + ["if (k == 1) continue;", "if (k == 2) break;", "}"]
    elif ctx == "after":
        body = ["{"] + before + idecl + iu + ["}"] + ouse
    src = "#include <stdio.h>\n"
    src += "struct S { int a; int x; };\n"
    src += "typedef int T3[3];\n"
    src += "int g = 6;\nstruct S sg = {7, 8};\nint ra[2][3] = {{1,2,3},{4,5,6}};\n"
    src += S(glob)
    src += "static int use(int *p, int c) { int s = 0, q; for (q = 0; q < c; q++) s += p[q]; return s; }\n"
    src += S("int f(int n%s) {\n" % (param or ""))
    src += "    int i = 0, j = 0, k = 0, r = 0;\n"
    src += indent([S(l) for l in outer_decl], "    ")
    src += indent([S(l) for l in rng.sample(outer_use, min(1, len(outer_use)))], "    ")
    src += indent([S(l) for l in body], "    ")
    src += indent([S(l) for l in ouse], "    ")
    src += "    return r;\n}\n"
    src += "int main(void) {\n"
    args = "4"
    if param == ", int @": args = "4, 11"
    elif param == ", int *@": args = "4, &g"
    src += "    printf(\"%d\\n\", f(" + args + "));\n    return 0;\n}\n"
    return src

BAD = [
    # (decl, misuse) pairs wrapped in nested blocks; array / VLA each
    "{ int @[3]; @ = g; }",
    "{ int @[3]; @++; }",
    "{ int @[3]; ++@; }",
    "{ int @[3]; @ += 1; }",
    "{ int @[3]; @[0]++; r += @[0]; }",
    "{ int @[3]; int *q = &@; r += q != 0; }",
    "{ int @[n]; @ = g; }",
    "{ int @[n]; @++; }",
    "{ int @[n]; ++@; }",
    "{ int @[n]; @ += 1; }",
    "{ int @[n]; @[0]++; r += @[0]; }",
    "{ int @[n]; int (*q)[3] = &@; r += q != 0; }",
    "{ int @[n]; r += (int)sizeof @; }",
    "{ int @[3]; r += (int)sizeof @; }",
    "{ char @[] = \"abc\"; r += (int)sizeof @; r += @[1]; }",
    "{ char @[3] = \"abcd\"; r += @[1]; }",
    "{ int @[3] = {1,2,3,4}; r += @[1]; }",
    "{ int @[2] = {1}; r += @[1]; }",
    "{ int @[n] = {1}; r += @[0]; }",
    "{ int @[n]; @ = 0; }",
    "{ int @[3] = g; r += @[0]; }",
    "{ int @[3]; int @; r += @; }",
    "{ int @[3]; for (i = 0; i < 3; i++) @[i] = i; return @; }",
    "{ int @[n]; for (i = 0; i < 3; i++) @[i] = i; return @; }",
    "{ int @[n]; r += @[n]; r += *@; r += @[0][0]; }",
    "{ int @[3]; r += @[0][0]; }",
    "{ int @[3]; r += *@[0]; }",
    "{ int @[n]; goto out; } out: r += 1;",
    "goto in; { int @[3]; in: r += @[0]; }",
    "goto in; { int @[n]; in: r += @[0]; }",
    "{ float @[3]; @ = 1.0f; }",
    "{ struct S @[3]; @ = sg; }",
    "{ struct S @[3]; @++; }",
    "{ int *@[3]; @ = &g; }",
    "for (int @[3] = {1,2,3}, q = 0; q < 1; q++) { @ = g; }",
    "for (int @[3] = {1,2,3}, q = 0; q < 1; q++) { @++; r += @[0]; }",
    "for (int @[3] = {1,2,3}, q = 0; q < 1; q++) { r += (int)sizeof @; r += @[1]; }",
    "{ int @[3] = {1,2,3}; { r += @[1]; int @; @ = 3; r += @; } r += @[2]; }",
    "{ int @; { int @[3]; @ = 1; } r += @; }",
    "{ int @[3]; { int @[n]; @ = 1; } r += @[0]; }",
    "{ int @[n]; { int @[3]; @++; } r += @[0]; }",
]

def gen_bad(seed):
    rng = random.Random(seed)
    global SP
    SP = rng.choice(["x", "a"])
    b = BAD[seed % len(BAD)]
    outer = rng.choice(["", "int @ = 1;", "int *@ = &g;", "int @[2] = {1, 2};", "static int @ = 3;", "enum { @ = 4 };", "struct S @ = {1, 2};"])
    pre = rng.choice(["", "lbl: ", "r++; "])
    src = "#include <stdio.h>\nstruct S { int a; int x; };\nint g = 6;\nstruct S sg = {7, 8};\n"
    src += S("int f(int n) {\n    int i = 0, r = 0;\n    %s\n    %s%s\n    return r;\n}\n" % (outer, pre, b))
    src += "int main(void) { printf(\"%d\\n\", f(4)); return 0; }\n"
    return src

def main():
    out, first, count = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    bad = len(sys.argv) > 4 and sys.argv[4] == "invalid"
    os.makedirs(out, exist_ok=True)
    for s in range(first, first + count):
        with open(os.path.join(out, "g%d.c" % s), "w") as f:
            f.write(gen_bad(s) if bad else gen(s))

main()
