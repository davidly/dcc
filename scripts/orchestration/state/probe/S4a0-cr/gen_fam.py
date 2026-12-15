"""Extra families for gen.py (name games, forward tags, loops, macros, long names, mutation, tables)."""
import random

HDR = """int sink;
int g1 = 4;
enum { E1 = 3, E2 = 5 };
enum GE { GA, GB };
struct P { int x; int y; };
int fnx(int v) { return v + 1; }
"""


def nm(rnd, i):
    """tag/enumerator/object/field/param same spelling hiding each other in both orders"""
    n = rnd.choice(["x", "Q", "E1", "GA", "S", "g1", "sink", "fnx", "P"])
    t = rnd.choice(["enum", "struct", "union"])
    shapes = []

    def span(var, tagn, kind=None):
        k = kind or rnd.choice(["enum", "struct", "union"])
        if k == "enum":
            return "enum %s { %s = 6, ZZ%d = 2 } %s = ZZ%d;" % (tagn, n if rnd.random() < 0.5 else "C%d" % i, i, var, i)
        return "%s %s { int f; char g; } %s = { 1 };" % (k, tagn, var)

    body = []
    for j in range(rnd.randint(2, 6)):
        c = rnd.random()
        if c < 0.2:
            body.append("{ int %s = %d; sink += %s; %s }" % (n, j, n, "{ enum { %s = 9 }; sink += %s; }" % (n, n) if rnd.random() < 0.3 else ""))
        elif c < 0.4:
            body.append("{ enum { %s = %d } e%d = %s; sink += e%d + %s; }" % (n, j + 4, j, n, j, n))
        elif c < 0.55:
            body.append("{ enum En%d { A%d = 1 } %s = A%d; sink += %s; { int A%d = 2; sink += A%d; } }" % (j, j, "v%d" % j, j, "v%d" % j, j, j))
        elif c < 0.7:
            body.append("{ struct %s { int f; } %s; %s.f = 3; sink += %s.f; }" % (n, "o%d" % j, "o%d" % j, "o%d" % j))
        elif c < 0.8:
            body.append("for (enum { %s = 1 } k%d = %s; k%d < n; k%d++) sink += %s + k%d;" % (n, j, n, j, j, n, j))
        elif c < 0.9:
            body.append("switch (n) { enum { %s = 2 } z%d = %s; case 0: sink += z%d; break; case %s: sink += 2; break; default: break; }" % (n, j, n, j, n))
        else:
            body.append("{ int %s[2]; struct S%d { int %s; } s%d; %s[1] = 2; s%d.%s = %s[1]; sink += s%d.%s; }" % (n, j, n, j, n, j, n, n, j, n))
    return HDR + "int %s0;\nint f(int n)\n{\n%s\nreturn sink;\n}\nint main(int n) { return f(n); }\n" % (n, "\n".join(body)) if False else (
        HDR + "int f(int n)\n{\n" + "\n".join(body) + "\nreturn sink;\n}\nint main(int n) { return f(n); }\n")


def fw(rnd, i):
    out = [HDR, "int f(int n)\n{\n"]
    for j in range(rnd.randint(2, 6)):
        t = rnd.choice(["T", "U", "P", "S1"])
        k = rnd.choice(["struct", "union"])
        c = rnd.random()
        if c < 0.3:
            out.append("{ %s %s *p; %s %s { int a; char b; } v = { 1 }; p = &v; sink += (p != 0); { %s %s { long q; } w = { 7 }; sink += (int)w.q; } sink += v.b; }\n" % (k, t, k, t, k, t))
        elif c < 0.5:
            out.append("%s %s { int a; };\n%s %s v%d;\nv%d.a = %d;\nsink += v%d.a;\n{ %s %s { char z; } w%d; w%d.z = 3; sink += w%d.z; }\n" % (k, t + str(j), k, t + str(j), j, j, j, j, k, t + str(j), j, j, j))
        elif c < 0.7:
            out.append("{ struct %s { int a; struct %s *next; } n1 = { 1, 0 }, *np = &n1; sink += np->a; }\n" % (t, t))
        elif c < 0.85:
            out.append("{ %s %s; int %s = 3; sink += %s; %s %s { int a; } w; w.a = %s; sink += w.a; }\n" % (k, t, t, t, k, t, t))
        else:
            out.append("{ %s %s { int a; } %s = { 4 }; { %s %s { char a; } y = { 2 }; sink += y.a; } sink += %s.a; }\n" % (k, t, t, k, t, t))
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def lp(rnd, i):
    out = [HDR, "static int sq(int v) { enum { K = 3 } r = K; struct W { int a; } w; w.a = v * 2 + r; return w.a; }\n",
           "inline int ln(int v) { enum { K2 = 4 } r = K2; return v + r; }\n"]
    out.append("int f(int n)\n{\nint s = 0;\n")
    for j in range(rnd.randint(2, 5)):
        c = rnd.random()
        if c < 0.3:
            out.append("for (int i%d = 0; i%d < 3; i%d++) { enum { K%d = 2 } e = K%d; int *p = &e; struct W%d { int a; int b; } w = { 1, 2 }; s += *p + w.a + sq(i%d) + w.b; }\n" % (j, j, j, j, j, j, j))
        elif c < 0.5:
            out.append("while (s < %d) { struct Q%d { int a; } q = { 1 }; int *pq = &q.a; s += *pq + sq(s); }\n" % (5 + j, j))
        elif c < 0.7:
            out.append("do { enum { M%d = 1 } e = M%d; int a[2] = { e, 2 }; int *pa = &a[1]; s += *pa; } while (s < %d);\n" % (j, j, 4 + j))
        elif c < 0.85:
            out.append("{ struct R%d { int a; } r = { %d }; struct R%d *pr = &r; s += pr->a + ln(r.a); }\n" % (j, j, j))
        else:
            out.append("for (struct Z%d { int a; } z = { 0 }; z.a < 3; z.a++) { int *pz = &z.a; s += *pz; { enum { Y%d = 7 } y = Y%d; s += y; } }\n" % (j, j, j))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def mc(rnd, i):
    out = [HDR]
    out.append("#define DEFS struct M%d { int a; char b; } mv = { 1, 2 }; sink += mv.a;\n" % i)
    out.append("#define ED enum { ME = 4, MF } me = MF; sink += me + ME;\n")
    out.append("#define BOTH(n) struct n { int a; } n##v = { 3 }; enum { n##E = 5 } n##e = n##E;\n")
    out.append("int f(int n)\n{\n")
    for j in range(rnd.randint(2, 6)):
        c = rnd.random()
        if c < 0.25:
            out.append("{ DEFS }\n")
        elif c < 0.45:
            out.append("{ ED }\n")
        elif c < 0.6:
            out.append("{ BOTH(T%d) sink += T%dv.a + T%de; }\n" % (j, j, j))
        elif c < 0.75:
            out.append("{ enum { L1 = 1 } a1 = L1; enum { L2 = 2 } a2 = L2; sink += a1 + a2; } { struct A1%d { int a; } x1 = { 1 }; struct A2%d { int b; } x2 = { 2 }; sink += x1.a + x2.b; }\n" % (j, j))
        elif c < 0.9:
            out.append("if (n) { DEFS } else { DEFS }\n")
        else:
            out.append("for (;;) { ED break; }\n")
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def ln(rnd, i):
    L = rnd.choice([26, 28, 29, 30, 31, 32, 33, 40, 62, 63, 64])
    names = ["".join(rnd.choice("abcdefghijklmnopqrstuvwxyz") for _ in range(L - 3)) + "%03d" % k for k in range(8)]
    out = [HDR, "int f(int n)\n{\n"]
    for j in range(rnd.randint(2, 5)):
        a, b, c, d = names[j], names[(j + 1) % 8], names[(j + 2) % 8][:rnd.choice([26, 29, 30, 31])], names[(j + 3) % 8][:rnd.choice([26, 29, 30, 31])]
        if c == d:
            d = d[:-1] + "Z"
        k = rnd.random()
        if k < 0.4:
            out.append("{ struct %s { int %s; } %s = { 3 }; sink += %s.%s; }\n" % (a, b, c, c, b))
        elif k < 0.8:
            out.append("{ enum %s { %s = 2, %s } %s = %s; sink += %s; }\n" % (a, b, c, d, c, d))
        else:
            out.append("{ union %s { int %s; char %s; } %s; %s.%s = 1; sink += %s.%s; }\n" % (a, b, c, d, d, b, d, b))
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def tb(rnd, i):
    nt = rnd.choice([7, 8, 9, 40, 120, 250, 255, 256, 257])
    out = [HDR, "int f(int n)\n{\n"]
    for j in range(nt):
        if rnd.random() < 0.5:
            out.append("{ struct T%d { int a; } v%d = { %d }; sink += v%d.a; }\n" % (j, j, j, j))
        else:
            out.append("{ enum { C%d_0 = %d, C%d_1 } v%d = C%d_1; sink += v%d; }\n" % (j, j % 9, j, j, j, j))
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def tb2(rnd, i):
    nt = rnd.choice([30, 60, 100, 200, 400])
    out = [HDR, "int f(int n)\n{\n"]
    for j in range(nt):
        out.append("struct T%d { int a; } v%d = { %d }; sink += v%d.a;\n" % (j, j, j, j))
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def tb3(rnd, i):
    nt = rnd.choice([20, 60, 120, 200])
    out = [HDR, "int f(int n)\n{\n"]
    for j in range(nt):
        out.append("enum { C%d_0, C%d_1 } v%d = C%d_1; sink += v%d;\n" % (j, j, j, j, j))
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


TD = "typedef int TI;\ntypedef struct P PT;\ntypedef enum { TA, TB } TE;\n"

BODIES = [
    ("struct", "int a;"),
    ("struct", "int a; char b;"),
    ("struct", "char a; int b : 3; int c : 5;"),
    ("struct", "int a; int : 0; int b;"),
    ("struct", "int a; int : 3; int b : 2;"),
    ("struct", "TI a; PT p; struct P q;"),
    ("struct", "int a[E1]; char b[E2];"),
    ("struct", "int (*fp)(int); int a;"),
    ("struct", "const int a; volatile int b;"),
    ("struct", "int a; int tail[];"),
    ("struct", "unsigned a : 4; signed b : 3; unsigned char c;"),
    ("struct", "long a; unsigned long b; unsigned char c;"),
    ("struct", "struct P *a; struct P b;"),
    ("struct", "TE e; int a;"),
    ("struct", "int a[2][3]; char s[4];"),
    ("struct", "float f; int a;"),
    ("union", "int a; char b;"),
    ("union", "long a; int b; char c[3];"),
    ("union", "int a : 3; int b;"),
    ("union", "struct P p; int a;"),
]

DECLS = [
    "v",
    "*v",
    "v[2]",
    "v[n + 1]",
    "(*v)(int)",
    "*v[2]",
    "(*v)[2]",
    "v, w",
    "v, *w",
    "v[2], *w",
    "v, w[2], (*u)(int)",
    "v[2][2]",
    "mk(int)",
    "*mk(int), v",
    "(*mk(int))(int)",
    "v = { 0 }",
    "v[2] = { { 0 } }",
    "v = { 0 }, w = { 0 }",
    "",
]


def dk(rnd, i):
    out = [HDR, TD, "int f(int n)\n{\nint s = 0;\n"]
    for j in range(rnd.randint(2, 6)):
        kw, body = rnd.choice(BODIES)
        if rnd.random() < 0.3:
            body = body.replace("int a", "int z", 1) if "int a" in body else body
        tn = rnd.choice(["", "T%d" % j, "T%d" % j])
        if rnd.random() < 0.2:
            # enum
            ek = rnd.choice(["A%d", "A%d = 2, B%d", "A%d = 1, B%d = 5, C%d", "A%d = E1, B%d = sizeof(int)"])
            cons = ek.replace("%d", str(j))
            kw, body = "enum", cons
        decl = rnd.choice(DECLS)
        if kw == "enum":
            ds = [d for d in DECLS if "=" not in d and "n + 1" not in d and "{" not in d]
            decl = rnd.choice(ds + ["v = A%d" % j])
        qual = rnd.choice(["", "", "", "const ", "volatile ", "register ", "static ", "auto ", "static const "])
        post = rnd.choice(["", "", "", " const", " volatile"])
        if decl in ("",) :
            qual = ""
        if "static" in qual and ("n + 1" in decl):
            decl = "v"
        if ("register" in qual) and ("[" in decl):
            qual = ""
        if "mk(" in decl:
            qual = ""
        if "const" in qual or "const" in post:
            if kw != "enum" and "{" not in decl and "mk(" not in decl and decl and "*" not in decl and "(" not in decl:
                decl = ", ".join(x.strip() + " = { 0 }" if "[" not in x else x.strip() + " = { { 0 } }" for x in decl.split(",")) if kw != "enum" else decl
        text = "%s%s%s%s { %s }%s %s;" % (qual, kw, " " + tn if tn else "", "", body, post, decl)
        if rnd.random() < 0.3:
            text = "{ " + text + " s += 1; }"
        out.append(text + "\n")
        if rnd.random() < 0.4:
            out.append("s += %d;\n" % j)
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def mf(rnd, i):
    out = [HDR, TD, "int f(int n)\n{\nint s = 0;\n"]
    for j in range(rnd.randint(2, 6)):
        nm_ = rnd.choice(["x", "Q", "E1", "n", "s", "sink", "g1", "GA", "TA"])
        kw = rnd.choice(["struct", "union"])
        mem = rnd.choice(["int %s;", "int %s[2];", "char %s;", "int %s : 3;", "struct P %s;", "enum { M%d } %s;"])
        if "M%d" in mem:
            mem = mem.replace("M%d", "M%d" % (j + 50 * i))
        body = mem % nm_ if "%s" in mem else mem
        kind = rnd.random()
        if kind < 0.4:
            out.append("{ int %s = 1; %s T%d { %s } v%d; s += %s; }\n" % (nm_, kw, j, body, j, nm_))
        elif kind < 0.7:
            out.append("{ enum { %s = 4 }; %s T%d { %s } v%d; s += %s; }\n" % (nm_, kw, j, body, j, nm_)) if nm_ not in ("E1", "GA", "TA") else out.append("%s T%d { %s } v%d; s += 1;\n" % (kw, j, body, j))
        else:
            out.append("%s T%d { %s } v%d;\ns += sizeof(v%d) + %s;\n" % (kw, j, body, j, j, "n" if nm_ != "n" else "1"))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def lb(rnd, i):
    out = [HDR, TD, "int f(int n)\n{\nint s = 0;\n"]
    for j in range(rnd.randint(2, 5)):
        c = rnd.random()
        k = rnd.choice(["struct T%d { int a; } v%d = { 1 };" % (j, j), "enum { Z%d = 3 } v%d = Z%d;" % (j, j, j), "enum E%d { Y%d, X%d } v%d = X%d;" % (j, j, j, j, j), "union U%d { int a; char b; } v%d = { 2 };" % (j, j)])
        use = "s += v%d%s;" % (j, ".a" if ("struct" in k or "union" in k) else "")
        if c < 0.25:
            out.append("L%d: %s %s\nif (s < %d) goto L%d;\n" % (j, k, use, 3, j) if False else "L%d: ;\n%s %s\nif (s < 3) { s++; goto L%d; }\n" % (j, k, use, j))
        elif c < 0.45:
            out.append("goto M%d;\ns++;\nM%d: ;\n%s %s\n" % (j, j, k, use))
        elif c < 0.65:
            out.append("switch (n) { %s case 0: s += 1; break; case 1: { %s %s } break; default: s += 2; }\n" % (k.replace("v%d" % j, "w%d" % j) if False else k, k.replace("T%d" % j, "TT%d" % j).replace("Z%d" % j, "ZZ%d" % j).replace("E%d" % j, "EE%d" % j).replace("Y%d" % j, "YY%d" % j).replace("X%d" % j, "XX%d" % j).replace("U%d" % j, "UU%d" % j), use))
        elif c < 0.8:
            out.append("if (n) { return s + %d; } %s %s\n" % (j, k, use))
        elif c < 0.9:
            out.append("do { %s %s if (s > 100) break; } while (s < 3);\n" % (k, use))
        else:
            out.append("for (;;) { %s %s if (n) break; continue; }\n" % (k, use))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def bg(rnd, i):
    nt = [250, 500, 1000, 2000, 4000, 8000][i % 6]
    out = [HDR, "int f(int n)\n{\n"]
    for j in range(nt):
        if j % 3 == 0:
            out.append("{ struct T%d { int a; } v%d = { %d }; sink += v%d.a; }\n" % (j % 200, j, j, j))
        elif j % 3 == 1:
            out.append("{ enum { C%d_0 = %d, C%d_1 } v%d = C%d_1; sink += v%d; }\n" % (j % 100, j % 9, j % 100, j, j % 100, j))
        else:
            out.append("{ int k%d = %d; sink += k%d; }\n" % (j, j, j))
    out.append("return sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def il(rnd, i):
    out = [HDR]
    ncal = rnd.randint(1, 3)
    names = ["x", "v", "n", "s", "a", "Q", "T"]
    for c in range(ncal):
        a = rnd.choice(names)
        b = rnd.choice(names)
        body = []
        for j in range(rnd.randint(1, 3)):
            k = rnd.random()
            if k < 0.4:
                body.append("{ struct T%d { int %s; int q; } %s = { %s, 2 }; r += %s.%s + %s.q; }" % (j, b, a if a != b else a + "1", "p", a if a != b else a + "1", b, a if a != b else a + "1"))
            elif k < 0.7:
                body.append("for (enum { Q%d = 1 } %s = Q%d; %s < p + 2; %s++) { int *pp = &%s; r += *pp; }" % (j, a + "k", j, a + "k", a + "k", a + "k"))
            else:
                body.append("{ enum { %s%d = 3 } %s = %s%d; r += %s; }" % (a.upper() + "Z", j, b + "e", a.upper() + "Z", j, b + "e"))
        out.append("%sint cal%d(int p)\n{\nint r = 0;\n%s\nreturn r + p;\n}\n" % (rnd.choice(["static ", "static ", "inline ", ""]), c, "\n".join(body)))
    out.append("int f(int n)\n{\nint s = 0;\n")
    for j in range(rnd.randint(2, 5)):
        k = rnd.random()
        a = rnd.choice(names)
        if k < 0.4:
            out.append("for (int i = 0; i < 3; i++) { struct W%d { int %s; } w = { i }; int *pw = &w.%s; s += *pw + cal%d(s); }\n" % (j, a, a, rnd.randrange(ncal)))
        elif k < 0.7:
            out.append("{ enum { M%d = 2 } e = M%d; s += cal%d(e) + cal%d(s); }\n" % (j, j, rnd.randrange(ncal), rnd.randrange(ncal)))
        else:
            out.append("while (s < %d) { union V%d { int %s; char c; } u = { 1 }; s += u.%s + cal%d(1); }\n" % (4 + j, j, a, a, rnd.randrange(ncal)))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def st(rnd, i):
    out = [HDR, "int f(int n)\n{\nint s = 0;\n"]
    for j in range(rnd.randint(2, 6)):
        k = rnd.random()
        a = rnd.choice(["x", "Q", "q%d" % j, "v"])
        if k < 0.25:
            out.append("{ static int %s = %d; %s++; struct S%d { int a; } w = { %s }; s += w.a; }\n" % (a, j, a, j, a))
        elif k < 0.5:
            out.append("{ static struct SS%d { int a; } %s = { %d }; enum { Z%d = 2 } e = Z%d; s += %s.a + e; }\n" % (j, a, j, j, j, a))
        elif k < 0.75:
            out.append("{ static int %s[2]; enum { Y%d = 1 } e = Y%d; %s[e] = e; s += %s[1]; { static int %s = 3; s += %s; } }\n" % (a, j, j, a, a, a, a))
        else:
            out.append("{ extern int sink; struct E%d { int a; } w = { 1 }; sink += w.a; static union U%d { int a; char b; } u; u.a = 2; s += u.a; }\n" % (j, j))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def ty(rnd, i):
    out = [HDR, TD, "int f(int n)\n{\nint s = 0;\n"]
    for j in range(rnd.randint(2, 6)):
        k = rnd.random()
        if k < 0.3:
            out.append("{ typedef struct T%d { int a; } TT%d; struct U%d { int b; } u = { 1 }; TT%d v = { 2 }; s += u.b + v.a; }\n" % (j, j, j, j))
        elif k < 0.5:
            out.append("{ typedef enum { K%d = 2 } TK%d; enum { L%d = 3 } l = L%d; TK%d k = K%d; s += l + k; }\n" % (j, j, j, j, j, j))
        elif k < 0.7:
            out.append("{ struct S%d { int a; } v = { 1 }; typedef struct S%d TS%d; TS%d w = v; s += w.a; }\n" % (j, j, j, j))
        elif k < 0.85:
            out.append("{ typedef int TI%d; struct S%d { TI%d a; } v = { 1 }; TI%d x = v.a; s += x; }\n" % (j, j, j, j))
        else:
            out.append("{ struct S%d { int a; } v = { 1 }; { typedef int TI%d; TI%d y = v.a; s += y; } enum { W%d = 2 } e = W%d; s += e; }\n" % (j, j, j, j, j))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def er(rnd, i):
    spans = [
        ("struct T { int a; char b; } v = { 1, 2 };", "v", "struct"),
        ("const struct T { int a; } v = { 1 };", "v", "cstruct"),
        ("struct T { int a; } const v = { 1 };", "v", "cstruct"),
        ("struct T { int a; } v[2];", "v", "sarr"),
        ("struct T { int a; } *v = 0;", "v", "sptr"),
        ("register struct T { int a; } v = { 1 };", "v", "rstruct"),
        ("enum { K = 2 } v = K;", "v", "enum"),
        ("const enum { K = 2 } v = K;", "v", "cenum"),
        ("enum { K = 2 } v[2];", "v", "earr"),
        ("register enum { K = 2 } v = K;", "v", "renum"),
        ("volatile enum { K = 2 } v = K;", "v", "venum"),
        ("union U { int a; char b; } v = { 1 };", "v", "union"),
        ("enum { K = 2 } *v = 0;", "v", "eptr"),
    ]
    errs = [
        "v.zz = 1;", "v = 1;", "v++;", "&v = 0;", "v();", "v->a = 1;", "v.a = 1;", "*v = 1;", "v[1] = 1;", "K = 3;",
        "sink = v;", "sink = &v;", "sink = v + 1;", "if (v) sink++;", "v = v;", "sink = sizeof(v);", "sink = v.a;",
        "sink = *v;", "sink = v->a;", "sink = v[0].a;", "sink = (int)v;", "sink = -v;", "sink = !v;", "return v;", "v.a++;",
        "sink = K + zz;", "sink = (struct T *)v;", "sink = v.b + v.a;", "goto nolabel;", "break;", "case 1: ;", "int v;",
        "struct T v;", "enum { K = 3 };", "{ int zz = sizeof(struct NOPE); }", "sink = sizeof(struct NOPE);", "struct NOPE w; w.a = 1;",
    ]
    out = [HDR, "int f(int n)\n{\nint s = 0;\n"]
    for j in range(rnd.randint(1, 3)):
        sp = rnd.choice(spans)
        e = rnd.choice(errs)
        if rnd.random() < 0.5:
            out.append("{ %s %s }\n" % (sp[0], e))
        else:
            out.append("{ %s s += 1; { %s } }\n" % (sp[0], e))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


def us(rnd, i):
    out = [HDR]
    out.append("struct B { int a; int b; char c; };\n")
    out.append("int take(struct B *p) { p->a += 1; return p->b; }\n")
    out.append("int byval(struct B v) { return v.a + v.c; }\n")
    out.append("struct B mkb(int x) { struct B r; r.a = x; r.b = x + 1; r.c = 2; return r; }\n")
    out.append("int takei(int *p) { *p += 2; return *p; }\n")
    out.append("int f(int n)\n{\nint s = 0;\n")
    for j in range(rnd.randint(2, 6)):
        k = rnd.randrange(14)
        e = rnd.random() < 0.5  # span in a loop
        pre, post = ("for (int i%d = 0; i%d < 3; i%d++) {" % (j, j, j), "}") if e else ("{", "}")
        if k == 0:
            body = "struct B v = { 1, 2, 3 }; s += take(&v) + v.a;"
        elif k == 1:
            body = "struct B v = mkb(s); struct B w = v; w.a += n; s += byval(w) + v.b;"
        elif k == 2:
            body = "enum { K = 2 } e = K; s += takei((int *)&e) + e;"
        elif k == 3:
            body = "struct B v[3] = { { 1, 2, 3 } }; int q; for (q = 0; q < 3; q++) v[q].a = q + n; s += v[2].a + take(&v[1]);"
        elif k == 4:
            body = "union Un { int a; char b[2]; } u = { 258 }; s += u.b[0] + u.b[1] + u.a;"
        elif k == 5:
            body = "struct B v = { 1, 2, 3 }, *p = &v; p->a = n; s += p->a + v.a; p++; s += (int)(p - &v);"
        elif k == 6:
            body = "enum Dir { UP, DOWN = 5, LEFT } d = LEFT; switch (d) { case UP: s++; break; case DOWN: s += 2; break; default: s += d; } s += d == LEFT;"
        elif k == 7:
            body = "volatile struct B v = { 1, 2, 3 }; v.a = n; s += v.a + v.b;"
        elif k == 8:
            body = "struct B v = { 1, 2, 3 }; int *p = &v.b; *p += n; s += v.b; struct B *q = &v; s += q->b;"
        elif k == 9:
            body = "struct { int a; } *anon0 = 0; struct Bt { int a; char c[3]; } v = { 5, { 1, 2, 3 } }; s += v.c[n & 1] + v.a; s += anon0 == 0;"
        elif k == 10:
            body = "enum { A0 = 1, A1 = 4 } arr[2] = { A0, A1 }; s += arr[n & 1] + sizeof(arr);"
        elif k == 11:
            body = "struct Bf { unsigned a : 3; unsigned b : 5; int c; } v = { 1, 2, 3 }; v.a += n; v.b = v.a + 1; s += v.a + v.b + v.c;"
        elif k == 12:
            body = "register struct Bq { int a; int b; } v = { 1, 2 }; v.a += n; s += v.a + v.b;"
        else:
            body = "struct Bs { int a; } v = { 1 }; struct Bs *pp[2]; pp[0] = &v; pp[1] = &v; pp[n & 1]->a += 2; s += v.a;"
        out.append("%s %s %s\n" % (pre, body, post))
    out.append("return s + sink;\n}\nint main(int n) { return f(n); }\n")
    return "".join(out)


FAMILIES = {"nm": nm, "fw": fw, "lp": lp, "mc": mc, "ln": ln, "tb": tb, "tb2": tb2, "tb3": tb3, "dk": dk, "mf": mf, "lb": lb, "bg": bg, "il": il, "st": st, "ty": ty, "er": er, "us": us}
