#!/usr/bin/env python3
"""S2e8a hunt: parent compiler vs the new compiler, blocks and for-inits that define enum and struct/union tags.

usage: hunt8.py N SEED [valid|directed|mutate]
valid:    random programs; blocks declare enum/struct/union tags with bodies in every shape the batch must handle
          (qualifiers before and after, several declarators, bit-fields, flexible members, nested tags, tags in
          dimensions and initializers, forward-then-complete, shadowed tags, enumerators hiding objects and objects
          hiding enumerators, for-init and switch-body spans, anonymous tags, macro and #include spans, statics,
          inline helpers).
directed: a fixed list of shapes, valid and invalid.
mutate:   valid programs with one random token-level mutation (invalid programs, text and line of diagnostics
          must stay the same).
Every program is compiled with the parent and the new compiler (audit on/off x plain/-g/-gline/-fno-narrow/-fstack-check);
.MAC (line 1 included, modulo the work path), stdout, stderr and rc must agree, and no `#d<digit>` may appear in the
new output. The pre-id MIR and the AST fields of the instrumented trees (s2e8-g4p/-g4c) are compared too (HUNT_G4=1).
The new compiler also runs with DCC_BIND_STATS=1 DCC_BIND_AUDIT=1 to total the S2e8 counters.
"""
import os
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

NEW = os.environ.get("HUNT_NEW", "/home/dave/dcc-wt/s2e8/dcc")
OLD = os.environ.get("HUNT_OLD", "/home/dave/dcc-wt/s2e8-base/dcc")
G4P = "/home/dave/dcc-wt/s2e8-g4p/dcc"
G4C = "/home/dave/dcc-wt/s2e8-g4c/dcc"
WORK = Path(os.environ.get("HUNT_WORK", "/home/dave/dcc-plan/probe/S2e8/hunt-work"))

GLOBALS = """\
enum { E1 = 3, E2 = 5 };
enum E3 { EA, EB };
typedef int TI;
struct P { int x; int y; };
union U { int i; char c[2]; };
int g1 = 4, ga[4] = { 1, 2, 3, 4 };
struct P gs = { 1, 2 };
int sink;
int fnx(int v) { return v + 1; }
"""
HEADER = "struct HP { int hx; char hy; } hv_unused_decl_marker;\n"
CLASH = ["E1", "E2", "EA", "EB", "g1", "a", "b", "r", "sink", "gs", "ga"]


class Gen:
    def __init__(self, rnd):
        self.r = rnd
        self.n = 0
        self.scopes = []
        self.tags = []      # (kind, tag, first_int_field, complete) of tags visible, by scope
        self.tagmarks = []
        self.has_header = False
        self.macros = []

    def uid(self):
        self.n += 1
        return self.n

    # --- scope model -----------------------------------------------------------------------------------------
    def push(self):
        self.scopes.append({})
        self.tagmarks.append(len(self.tags))

    def pop(self):
        self.scopes.pop()
        del self.tags[self.tagmarks.pop():]

    def declare(self, name, kind, lv=None):
        self.scopes[-1][name] = (kind, lv or name)

    def visible(self):
        seen = {}
        for sc in self.scopes:
            seen.update(sc)
        return seen

    def lvalues(self):
        return [v[1] for k, v in self.visible().items() if v[0] == "lv"]

    def rvalues(self):
        return [v[1] for k, v in self.visible().items() if v[0] in ("lv", "const")]

    def expr(self):
        r = self.r
        pool = self.rvalues() + ["a", "b", "g1", "E1"]
        c = r.random()
        x = r.choice(pool)
        if c < 0.35:
            return x
        if c < 0.6:
            return "%s %s %s" % (x, r.choice("+-*&|^"), r.choice(pool + ["1", "2", "3"]))
        if c < 0.75:
            return "(%s) ? %s : %s" % (x, r.choice(pool), r.choice(["1", "7"]))
        if c < 0.85:
            return "sizeof(int) + %s" % x
        return "%s << 1" % x

    # --- tag declarations ------------------------------------------------------------------------------------
    def fields(self, allow_nested=True, flex=False):
        r = self.r
        fs = []
        first_int = None
        for i in range(r.randint(1, 4)):
            nm = "f%d" % i
            k = r.random()
            if k < 0.3:
                fs.append("int %s;" % nm)
                first_int = first_int or nm
            elif k < 0.42:
                fs.append("char %s;" % nm)
                first_int = first_int or nm
            elif k < 0.5:
                fs.append("long %s;" % nm)
                first_int = first_int or nm
            elif k < 0.58:
                fs.append("int %s[2];" % nm)
            elif k < 0.66:
                fs.append("int %s : 3;" % nm)
            elif k < 0.72:
                fs.append("struct Q%d *%s;" % (self.uid(), nm))
            elif k < 0.78:
                fs.append("unsigned char %s;" % nm)
                first_int = first_int or nm
            elif k < 0.84 and allow_nested:
                t = "NI%d" % self.uid()
                fs.append("struct %s { int ia; char ib; } %s;" % (t, nm))
            elif k < 0.89 and allow_nested:
                fs.append("union { int ua; char ub[2]; } %s;" % nm)
            elif k < 0.94 and allow_nested:
                fs.append("enum { NK%d = 2 } %s;" % (self.uid(), nm))
            elif k < 0.97 and allow_nested:
                fs.append("struct { int sa; } %s;" % nm)
            else:
                fs.append("struct P %s;" % nm)
        if flex:
            fs.insert(0, "int fl_n;")
            fs.append("char fl_d[];")
            first_int = first_int or "fl_n"
        return fs, first_int

    def struct_decl(self, in_for=False):
        r = self.r
        kw = r.choice(["struct", "struct", "union"])
        anon = r.random() < 0.12
        tag = "" if anon else "T%d" % self.uid()
        flex = False
        fs, fi = self.fields(flex=flex)
        if kw == "union" and fi is None:
            fs.append("int fu;")
            fi = "fu"
        body = "%s%s { %s }" % (kw, (" " + tag) if tag else "", " ".join(fs))
        pre = ""
        post = ""
        q = r.random()
        if q < 0.12:
            pre = "const "
        elif q < 0.24:
            pre = "volatile "
        elif q < 0.3:
            pre = "static "
        elif q < 0.34:
            pre = "static "
        elif q < 0.4:
            post = " const"
        elif q < 0.44:
            post = " volatile"
        const = "const" in pre or "const" in post
        text = ""
        names = []
        if in_for:
            v = "fv%d" % self.uid()
            text = "%s%s%s %s = { 0 }" % (pre.replace("static ", "").replace("register ", ""), body, post, v)
            if fi:
                names.append((v + "." + fi, v))
            return text, names, (kw, tag, fi)
        decls = []
        form = r.randrange(11)
        v = r.choice(CLASH) if r.random() < 0.08 and "a" != "" else "v%d" % self.uid()
        if v in ("r", "a", "b"):
            v = "v%d" % self.uid()
        init = " = { 0 }" if (const or r.random() < 0.3) else ""
        if flex:
            form = 5
        if form == 0 or form == 1:
            decls.append(v + init)
            if fi:
                names.append((v + "." + fi, v))
        elif form == 2:
            decls.append("%s[3]" % v)
            if fi:
                names.append(("%s[1].%s" % (v, fi), v))
        elif form == 3:
            p = "p%d" % self.uid()
            decls.append(v + (init if const else ""))
            if const and not init:
                decls[-1] += " = { 0 }"
            decls.append("*%s = &%s" % (p, v))
            if fi:
                names.append(("%s->%s" % (p, fi), p))
        elif form == 4:
            decls.append("%s, %s" % (v + (init or (" = { 0 }" if const else "")), "w%d" % self.uid()))
        elif form == 5:
            p = "p%d" % self.uid()
            decls.append("*%s" % p)
            names.append((p, p)) if False else None
        elif form == 6:
            decls.append("%s[3]" % v)
            decls.append("*p%d" % self.uid())
            decls.append("(*f%d)(void)" % self.uid())
        elif form == 7 and not const:
            decls.append("%s" % v)
            decls.append("a%d[2]" % self.uid())
        else:
            decls.append(v + (init or (" = { 0 }" if const else "")))
            if fi and not const:
                names.append((v + "." + fi, v))
        text = "%s%s%s %s" % (pre, body, post, ", ".join(decls))
        return text, names, (kw, tag, fi)

    def enum_decl(self, in_for=False):
        r = self.r
        tag = "" if r.random() < 0.5 else "En%d" % self.uid()
        cn = []
        parts = []
        for i in range(r.randint(1, 4)):
            nm = r.choice(CLASH) if (r.random() < 0.1 and i == 0) else "K%d_%d" % (self.uid(), i)
            if nm in ("a", "b", "r"):
                nm = "K%d_%d" % (self.uid(), i)
            c = r.random()
            if c < 0.4:
                parts.append(nm)
            elif c < 0.65:
                parts.append("%s = %d" % (nm, r.randint(-3, 9)))
            elif c < 0.78 and cn:
                parts.append("%s = %s + 1" % (nm, cn[-1]))
            elif c < 0.88:
                parts.append("%s = sizeof(int)" % nm)
            elif c < 0.94:
                parts.append("%s = (1 << %d)" % (nm, r.randint(0, 4)))
            else:
                parts.append("%s = sizeof(struct Z%d { int zq; })" % (nm, self.uid()))
            cn.append(nm)
        body = "enum%s { %s%s }" % ((" " + tag) if tag else "", ", ".join(parts), r.choice(["", ""]))
        pre = r.choice(["", "", "", "const ", "volatile "])
        if in_for:
            v = r.choice(["i%d" % self.uid(), "i%d" % self.uid(), r.choice(CLASH[:5])])
            return "%s = %s" % (body, cn[0]) if False else (body, cn, v)
        form = r.randrange(8)
        v = r.choice(CLASH[:6]) if r.random() < 0.15 else "e%d" % self.uid()
        if form == 0:
            return "%s%s;" % (pre, body), cn, None
        if form in (1, 2):
            return "%s%s %s = %s;" % (pre, body, v, cn[0]), cn, v
        if form == 3:
            return "%s%s %s[3];" % (pre if "const" not in pre else "", body, v), cn, None
        if form == 4:
            return "%s%s *p%d;" % (pre, body, self.uid()), cn, None
        if form == 5:
            w = "w%d" % self.uid()
            return "%s%s %s = %s, %s = %s;" % (pre, body, v, cn[0], w, cn[-1]), cn, v
        if form == 6:
            return "%s%s %s = %s, *p%d = 0;" % (pre.replace("const ", ""), body, v, cn[-1], self.uid()), cn, v
        return "%s%s %s = %s;" % (pre, body, v, cn[0]), cn, v

    # --- statements ----------------------------------------------------------------------------------------------
    def decl(self):
        r = self.r
        k = r.random()
        if k < 0.42:
            text, names, tinfo = self.struct_decl()
            for lv, v in names:
                self.declare(v if "." not in lv and "->" not in lv and "[" not in lv else v, "lv", lv)
            if tinfo[1] and tinfo[2] is not None:
                self.tags.append(tinfo)
            return text + ";"
        if k < 0.7:
            text, cn, v = self.enum_decl()
            for c in cn:
                self.declare(c, "const")
            if v:
                self.declare(v, "lv")
            return text
        if k < 0.76:
            t = "FW%d" % self.uid()
            v = "fw%d" % self.uid()
            self.declare(v, "lv", v + ".m")
            return "struct %s *pf%d; struct %s { int m; int n; } %s; pf%d = &%s;" % (t, self.n, t, v, self.n, v)
        if k < 0.82 and self.tags:
            kw, tag, fi = r.choice(self.tags)
            v = "u%d" % self.uid()
            self.declare(v, "lv", "%s.%s" % (v, fi))
            return "%s %s %s;" % (kw, tag, v)
        if k < 0.88:
            t = "DM%d" % self.uid()
            v = "buf%d" % self.uid()
            return "char %s[sizeof(struct %s { int dq; char dw; })]; sink += sizeof(%s);" % (v, t, v)
        if k < 0.92:
            t = "IN%d" % self.uid()
            v = "n%d" % self.uid()
            self.declare(v, "lv")
            return "int %s = sizeof(struct %s { int iq; });" % (v, t)
        if k < 0.95:
            t = "SH%d" % self.uid()
            v = "sh%d" % self.uid()
            self.declare(v, "lv", v + ".m")
            return "struct %s { int m; } %s; { struct %s { char w; long z; } in; %s.m = sizeof(in); }" % (t, v, t, v)
        if k < 0.97 and self.macros:
            return self.r.choice(self.macros)
        v = "x%d" % self.uid()
        self.declare(v, "lv")
        return "int %s = %s;" % (v, self.expr())

    def stmt(self, depth):
        r = self.r
        k = r.random()
        lvs = self.lvalues()
        if k < 0.3 and lvs:
            return "%s = %s;" % (r.choice(lvs), self.expr())
        if k < 0.5:
            return "r += %s;" % self.expr()
        if k < 0.55:
            return "sink += sizeof(%s);" % r.choice(["int", "long", r.choice(self.rvalues() + ["a"])])
        if depth <= 0:
            return "r++;"
        if k < 0.64:
            return "if (%s) %s else %s" % (self.expr(), self.block(depth - 1), self.block(depth - 1))
        if k < 0.72:
            self.push()
            i = "i%d" % self.uid()
            self.declare(i, "lv")
            s = "for (int %s = 0; %s < 2; %s++) %s" % (i, i, i, self.block(depth - 1))
            self.pop()
            return s
        if k < 0.84:
            return self.for_tag(depth)
        if k < 0.92:
            return self.switch(depth)
        return self.block(depth - 1)

    def for_tag(self, depth):
        r = self.r
        self.push()
        if r.random() < 0.5:
            kw = r.choice(["struct", "struct", "union"])
            tag = "" if r.random() < 0.2 else "FT%d" % self.uid()
            body = "%s%s { int i; char c; }" % (kw, (" " + tag) if tag else "")
            v = "fi%d" % self.uid()
            self.declare(v, "lv", v + ".i")
            head = "%s %s = { 0 }; %s.i < 2; %s.i++" % (body, v, v, v)
        else:
            text, cn, v = self.enum_decl(in_for=True)
            for c in cn:
                self.declare(c, "const")
            self.declare(v, "lv")
            head = "%s %s = %s; %s < %s + 2; %s++" % (text, v, cn[0], v, cn[0], v)
        s = "for (%s) %s" % (head, self.block(depth - 1))
        self.pop()
        return s

    def switch(self, depth):
        self.push()
        out = ["switch (%s) {" % r_expr(self)]
        self.r.shuffle([0])
        out.append("case 0: ;")
        for _ in range(self.r.randint(1, 2)):
            out.append(self.decl())
        for _ in range(self.r.randint(1, 3)):
            out.append(self.stmt(depth - 1))
        out.append("break; case 1: r += 2; break; default: break; }")
        self.pop()
        return " ".join(out)

    def block(self, depth):
        self.push()
        parts = ["{"]
        for _ in range(self.r.randint(1, 3)):
            parts.append(self.decl() if self.r.random() < 0.55 else self.stmt(depth))
        for _ in range(self.r.randint(1, 3)):
            parts.append(self.stmt(depth))
        parts.append("}")
        self.pop()
        return "\n".join(parts)

    def function(self, i):
        self.scopes = [{"a": ("lv", "a"), "b": ("lv", "b"), "r": ("lv", "r")}]
        self.tags = []
        kind = self.r.random()
        head = ("static " if kind < 0.2 else "") + ("inline " if kind < 0.1 else "")
        body = self.block(2)
        return "%sint fn%d(int a, int b)\n{\n int r = 0;\n%s\n return r;\n}\n" % (head, i, body)

    def program(self):
        parts = []
        if self.r.random() < 0.2:
            self.macros = ["struct MC%d { int m; } mc%d; mc%d.m = 1;" % (0, 0, 0)]
        out = [GLOBALS]
        if self.r.random() < 0.15:
            out.append("#define DECLM struct DM { int m; char c; } dmv; dmv.m = a;\n")
            self.macros = ["DECLM r += dmv.m;"]
        nf = self.r.randint(1, 2)
        funcs = [self.function(i) for i in range(nf)]
        out.extend(funcs)
        calls = " + ".join("fn%d(argc, 2)" % i for i in range(nf))
        out.append("int main(int argc, char **argv) { (void)argv; return %s; }\n" % calls)
        return "\n".join(out)


def r_expr(g):
    return g.expr()


DIRECTED = [
    # forward then complete, tag shadowing, tag in nested scope
    "int main(void) { struct F *p; { struct F { int a; } v; v.a = 2; p = &v; return p->a; } }\n",
    "struct S { int a; }; int main(void) { struct S o; o.a = 1; { struct S { char c; } v; v.c = 2; return o.a + sizeof(v); } }\n",
    "int main(void) { struct S { int a; } v; { struct S { long l; } w; w.l = 1; return sizeof(w) + v.a; } }\n",
    "int main(void) { struct S *p; struct S { int a; } v; p = &v; return p->a; }\n",
    "int main(void) { struct S { int a; } const v = { 3 }; return v.a; }\n",
    "int main(void) { volatile struct { int a; } v; v.a = 1; return v.a; }\n",
    "int main(void) { struct S { int a; } v[3], *p, (*f)(void); p = v; return p->a; }\n",
    "int main(void) { struct S { int a : 3; int b : 5; char c; } v; v.a = 1; v.b = 2; return v.a + v.b; }\n",
    "int main(void) { struct S { int n; char d[]; } *p = 0; return p == 0; }\n",
    "int main(void) { struct O { struct I { int a; } in; int b; } o; o.in.a = 1; o.b = 2; return o.in.a + o.b; }\n",
    "int main(void) { struct A { enum { K = 2 } k; } a; a.k = K; return a.k; }\n",
    "int main(void) { char b[sizeof(struct D { int a; })]; return sizeof(b); }\n",
    "int main(void) { int n = sizeof(struct Z { int q; }); return n; }\n",
    "int main(void) { struct S { int a; } v = { sizeof(struct T { int b; }) }; return v.a; }\n",
    "int main(void) { struct S { int a; } v; struct S w; w.a = 1; v.a = w.a; return v.a; }\n",
    # enumerators and objects
    "enum { E = 6 }; int main(int n) { for (enum { Q = 1 } E = Q; E < n; ) { n--; } return n; }\n",
    "enum { B = 6 }; int main(int n) { int r = 0; for (enum { Q = 1 } B = Q; B < n; B++) r += B; return r; }\n",
    "enum { B = 6 }; int main(int n) { enum { Q = 1 } B = Q; return B + n; }\n",
    "enum { B = 6 }; int main(int n) { { enum { Q = 1 } B = Q; n += B; } return n + B; }\n",
    "int B = 6; int main(int n) { { enum { B = 2 } z = B; n += z + B; } return n + B; }\n",
    "int B = 6; int main(int n) { { enum { Q = 2 } B = Q; n += B; } return n + B; }\n",
    "int main(int n) { int B = 6; { enum { B = 2 } z = B; n += z + B; } return n + B; }\n",
    "enum { E2 = 5 }; int main(int n) { { enum { Q = E2 } e = Q, E2 = 9; n += e + E2; } return n + E2; }\n",
    "int main(int n) { enum E { A, B = 5, C } e = C; switch (n) { case 0: ; enum F { X = 3 } f = X; n += f + e; break; } return n; }\n",
    "int main(int n) { for (struct F { int i; } f = { 0 }; f.i < n; f.i++) n -= 1; return n; }\n",
    "int main(int n) { for (struct { int i; } f = { 0 }; f.i < n; f.i++) n -= 1; return n; }\n",
    "int main(int n) { for (enum { Q = 1 } i = Q; i < 4; i++) n += i; return n; }\n",
    "int main(int n) { for (enum Er { Q0 = 1, Q1 } i = Q0; i <= Q1; i++) { struct S { int a; } s; s.a = i; n += s.a; } return n; }\n",
    "int main(int n) { static struct S { int a; } sv; sv.a += n; return sv.a; }\n",
    "int main(int n) { static enum { SA = 1 } se = SA; return se + n; }\n",
    # anonymous (fallback)
    "int main(int n) { struct { int a; } v; v.a = n; { struct { char c; } w; w.c = 1; return v.a + w.c; } }\n",
    "int main(int n) { union { int i; char c[2]; } u; u.i = n; return u.c[0]; }\n",
    "int main(int n) { struct { int a; } v = { sizeof(struct { char c; }) }; return v.a + n; }\n",
    # tag-only
    "int main(int n) { struct S { int a; }; struct S v; v.a = n; return v.a; }\n",
    "int main(int n) { enum { Q = 3 }; return Q + n; }\n",
    # typedef / static_assert spans
    "int main(int n) { typedef struct S { int a; } TS; TS v; v.a = n; return v.a; }\n",
    "int main(int n) { _Static_assert(sizeof(struct S { int a; }) == 2, \"x\"); return n; }\n",
    # failed lookups / partial failures: bad second declarator, unknown type
    "int main(int n) { struct S { int a; } v, w[0]; return n; }\n",
    "int main(int n) { struct S { int a; } v, *p = &undefinedname; return n; }\n",
    "int main(int n) { struct S { int a; } v = 1, w; return n; }\n",
    "int main(int n) { struct S { int a; int a; } v; return n; }\n",
    "int main(int n) { enum { Q = 1, Q = 2 } v; return n; }\n",
    "int main(int n) { enum { Q = 99999 } v = Q; return n; }\n",
    "int main(int n) { struct S { int a; } v; struct S { int b; } w; return n; }\n",
    "int main(int n) { enum { Q } v; enum { Q } w; return n; }\n",
    "int main(int n) { struct S { int a; } v; int v; return n; }\n",
    "int main(int n) { int v; struct S { int a; } v; return n; }\n",
    "int main(int n) { enum { Q = 1 } e; int e; return n; }\n",
    "int main(int n) { struct S { struct S x; } v; return n; }\n",
    "int main(int n) { struct S { int a; } v; return v.zz; }\n",
    "int main(int n) { struct S { int a; } v = { 1, 2 }; return n; }\n",
    "int main(int n) { enum { Q = n } v; return n; }\n",
    "int main(int n) { struct S { int a; } v } ; return n; }\n",
    "int main(int n) { struct S { int a; ; } v; return n; }\n",
    # macros
    "#define DECL struct M { int a; int b; } mv;\nint main(int n) { { DECL mv.a = n; return mv.a; } }\n",
    "#define DECL struct M { int a; int b; } mv;\nint main(int n) { { DECL mv.a = n; } { DECL mv.b = n; return mv.b; } }\n",
    "#define DECLE enum { MQ = 4 } me = MQ;\nint main(int n) { { DECLE n += me; } { DECLE n += me; } return n; }\n",
    "#define BODY { int a; int b; }\nint main(int n) { struct S BODY s; s.a = n; return s.a; }\n",
    "#define T(x) struct x { int m; } x##v;\nint main(int n) { T(A) T(B) Av.m = n; Bv.m = 2; return Av.m + Bv.m; }\n",
    # inline substitution
    "static int inl(int a) { struct S { int x; } s; s.x = a; return s.x; }\nint main(int n) { return inl(1) + inl(n) + inl(3); }\n",
    "static inline int inl(int a) { enum { Q = 2 } q = Q; { struct S { int x; } s; s.x = a + q; return s.x; } }\nint main(int n) { return inl(1) + inl(n); }\n",
    # many tags in one block
    "int main(int n) { struct A { int a; } a; struct B { int b; } b; union C { int c; char d; } c; enum D { DD = 1 } d = DD; a.a = n; b.b = a.a; c.c = b.b; return c.c + d; }\n",
]


def run(compiler, wd, flags, env_extra):
    env = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT", "G4_PREID",
                                                          "DCC_AST_DUMP")}
    env.update(env_extra)
    out = wd / "t.mac"
    if out.exists():
        out.unlink()
    try:
        p = subprocess.run(["timeout", "-k", "5", "60", compiler, "-I" + str(Path(compiler).parent), str(wd / "t.c"), "-o", str(out)] + flags,
                           env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, errors="replace")
    except Exception as e:
        return 124, "", "EXC %s" % e, None
    mac = out.read_text(errors="replace").replace(str(wd), "W") if out.exists() else None
    if mac is not None:
        lines = mac.split("\n", 1)
        mac = re.sub(r"built with .*", "built with V", lines[0]) + "\n" + (lines[1] if len(lines) > 1 else "")
    return p.returncode, p.stdout.replace(str(wd), "W"), p.stderr.replace(str(wd), "W"), mac


STAT_KEYS = ("S2e8.span_bound_struct", "S2e8.span_bound_enum", "S2e8.span_fallback.tag_only", "S2e8.span_fallback.anon",
             "S2e8.span_fallback.nested", "S2e8.span_fallback.multi", "S2e8.span_fallback.skip_failed",
             "S2e8.span_fallback.no_proof", "S2e8.span_fallback.unclean", "S2e8.span_fallback.overflow",
             "S2e8.span_fallback.generation", "S2e8.enum_hidden_pin", "S2c1.bind_gave_up", "S2c1.bind_spans",
             "S2c1.bind_skipped_span", "M1.rewrite.flag_unbound", "S2c2.id_insns", "S2c2.id_m1_agree")


def stats(wd):
    e = {k: v for k, v in os.environ.items() if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT")}
    e.update({"DCC_BIND_AUDIT": "1", "DCC_BIND_STATS": "1"})
    p = subprocess.run(["timeout", "-k", "5", "60", NEW, "-I" + str(Path(NEW).parent), str(wd / "t.c"), "-o", str(wd / "s.mac")],
                       env=e, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, errors="replace")
    return {key: sum(int(v) for v in re.findall(r"(?<![\w.])" + re.escape(key) + r"=(\d+)", p.stderr)) for key in STAT_KEYS}


def line_ok(x, y):
    if x == y:
        return True
    if x.startswith("PREID") and y.startswith("PREID"):
        xs = x.rsplit(" nm=", 1)
        ys = y.rsplit(" nm=", 1)
        if len(xs) == 2 and len(ys) == 2 and xs[0] == ys[0]:
            xn, _, xb = xs[1].partition(" bn=")
            yn, _, yb = ys[1].partition(" bn=")
            return (xn == yn or (yn.startswith("#d") and not xn.startswith("#"))) and \
                   (xb == yb or (yb.startswith("#d") and not xb.startswith("#")))
    return False


def g4(wd):
    res = []
    for comp in (G4P, G4C):
        env = dict(os.environ, G4_PREID="1", DCC_AST_DUMP="1")
        for k in ("DCC_BIND_AUDIT", "DCC_BIND_STATS"):
            env.pop(k, None)
        p = subprocess.run(["timeout", "-k", "5", "60", comp, "-I" + str(Path(comp).parent), str(wd / "t.c"), "-o", str(wd / "g.mac")],
                           env=env, text=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, errors="replace")
        res.append((p.returncode, p.stderr.replace(str(wd), "W").split("\n")))
    a, b = res
    return a[0] == b[0] and len(a[1]) == len(b[1]) and all(line_ok(x, y) for x, y in zip(a[1], b[1]))


FLAGSETS = ([], ["-g"], ["-gline"], ["-fno-narrow"], ["-fstack-check"])


def check(idx, src, do_g4, extra=None):
    with tempfile.TemporaryDirectory(dir=str(WORK)) as w:
        wd = Path(w)
        (wd / "t.c").write_text(src)
        (wd / "th.h").write_text(HEADER)
        diffs = []
        leaks = 0
        old = None
        for flags in FLAGSETS:
            old = run(OLD, wd, flags, {})
            for env in ({}, {"DCC_BIND_AUDIT": "1"}):
                new = run(NEW, wd, flags, env)
                ref = old if not env else run(OLD, wd, flags, env)
                if new != ref:
                    diffs.append((flags, env, ref, new))
                if any(isinstance(x, str) and re.search(r"#d[0-9]", x) for x in new):
                    leaks += 1
            if flags == []:
                base_old = old
        g4ok = g4(wd) if do_g4 else True
        cl = subprocess.run(["clang", "-fsyntax-only", "-w", str(wd / "t.c")], stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL).returncode
        st = stats(wd)
        return idx, diffs, leaks, (base_old[0], cl), st, g4ok


def mutate(rnd, src):
    toks = re.findall(r"\w+|\S", src)
    body = src.split("int fn0", 1)
    if len(body) < 2:
        return src
    head, rest = body[0], "int fn0" + body[1]
    k = rnd.randrange(7)
    lines = rest.split("\n")
    i = rnd.randrange(len(lines))
    ln = lines[i]
    if k == 0:                      # drop a ';' or '}' or '{'
        pos = [m.start() for m in re.finditer(r"[;{}]", ln)]
        if pos:
            p = rnd.choice(pos)
            ln = ln[:p] + ln[p + 1:]
    elif k == 1:                    # duplicate the line (same-scope redeclaration)
        lines.insert(i, ln)
    elif k == 2:                    # replace a name by a clashing one
        names = re.findall(r"\b[A-Za-z_]\w*\b", ln)
        if names:
            n = rnd.choice(names)
            ln = ln.replace(n, rnd.choice(CLASH), 1)
    elif k == 3:                    # swap struct/union/enum keyword
        ln = re.sub(r"\b(struct|union|enum)\b", lambda m: rnd.choice(["struct", "union", "enum"]), ln, 1)
    elif k == 4:                    # drop a field/enumerator separator
        pos = [m.start() for m in re.finditer(r"[,]", ln)]
        if pos:
            p = rnd.choice(pos)
            ln = ln[:p] + ln[p + 1:]
    elif k == 5:                    # inject a stray token
        p = rnd.randrange(len(ln) + 1)
        ln = ln[:p] + rnd.choice([" ; ", " , ", " } ", " { ", " = ", " struct "]) + ln[p:]
    else:                           # remove the line
        ln = ""
    lines[i] = ln
    return head + "\n".join(lines)


def main():
    n = int(sys.argv[1])
    seed = int(sys.argv[2])
    mode = sys.argv[3] if len(sys.argv) > 3 else "valid"
    WORK.mkdir(parents=True, exist_ok=True)
    if mode == "directed":
        srcs = list(DIRECTED)
    elif mode == "mutate":
        srcs = [mutate(random.Random(seed * 7919 + i), Gen(random.Random(seed * 100003 + i)).program()) for i in range(n)]
    else:
        srcs = [Gen(random.Random(seed * 100003 + i)).program() for i in range(n)]
    bad = 0
    leaks = 0
    g4bad = 0
    rcs = {}
    totals = {}
    withb = 0
    with ThreadPoolExecutor(max_workers=int(os.environ.get("HUNT_JOBS", "6"))) as ex:
        futs = [ex.submit(check, i, s, os.environ.get("HUNT_G4") == "1") for i, s in enumerate(srcs)]
        for f in futs:
            idx, diffs, lk, rc, st, g4ok = f.result()
            rcs[rc] = rcs.get(rc, 0) + 1
            leaks += lk
            for k, v in st.items():
                totals[k] = totals.get(k, 0) + v
            if st.get("S2e8.span_bound_struct", 0) + st.get("S2e8.span_bound_enum", 0) > 0:
                withb += 1
            if not g4ok:
                g4bad += 1
                path = WORK.parent / ("hunt8-g4-%s-%d-%d.c" % (mode, seed, idx))
                path.write_text(srcs[idx])
                print("G4DIFF", mode, seed, idx, "->", path)
            if diffs:
                bad += 1
                path = WORK.parent / ("hunt8-diff-%s-%d-%d.c" % (mode, seed, idx))
                path.write_text(srcs[idx])
                fl, env, old, new = diffs[0]
                print("DIFF", mode, seed, idx, fl, env, "rc", old[0], new[0], "mac-equal", old[3] == new[3],
                      "out-equal", old[1] == new[1], "err-equal", old[2] == new[2], "->", path)
            if lk:
                print("LEAK", mode, seed, idx)
    print("programs", len(srcs), "diffs", bad, "g4diffs", g4bad, "leaks", leaks, "programs-with-bound-tag-spans", withb,
          "histogram (dcc rc, clang rc)", rcs)
    print("totals", totals)


main()
