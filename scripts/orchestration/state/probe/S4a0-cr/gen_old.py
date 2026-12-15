#!/usr/bin/env python3
"""S2e8a code-review program generator (own, not the worker's hunt8.py).

usage: gen.py OUTDIR FAMILY COUNT SEED
Writes OUTDIR/<fam><nnnn>.c (8.3 names).  Families:
  rb   random blocks: scopes with enum/struct/union tag spans of every declarator kind + uses (valid by construction)
  nm   name games: tag/enumerator/object/field/param spelled the same, both orders, for-init, switch, labels
  fw   forward-declared/redefined tags in sibling and nested blocks, tag vs object spelling
  lp   spans inside loops, address-taken scalars/structs (object merges), inline-substituted callees
  mc   macro-expanded and #include-replayed definitions, two spans on one line
  ln   very long names (28..70 chars) for tags/objects/fields/enumerators
  mt   mutated invalid programs (diagnostics text+line)
  tb   table boundaries: many tags in a function (250..260 definitions), hundreds of enumerators/fields
  ep   edge shapes list (fixed, hand written)
"""
import os
import random
import sys
from pathlib import Path

HDR = """int sink;
int g1 = 4;
int ga[4] = { 1, 2, 3, 4 };
enum { E1 = 3, E2 = 5 };
enum GE { GA, GB };
typedef int TI;
struct P { int x; int y; };
union GU { int i; char c[2]; };
struct P gp = { 1, 2 };
int fnx(int v) { return v + 1; }
"""

HOT = ["x", "y", "v", "w", "p", "a", "b", "n", "Q", "E1", "A", "B", "g1", "T", "S", "m", "k", "r", "i", "j", "sink", "gp", "fnx", "GA"]


class Var:
    def __init__(self, name, kind, tag=None, rd=None, wr=None):
        self.name = name
        self.kind = kind  # i c s sp sa ip ia
        self.tag = tag
        self.rd = rd
        self.wr = wr


class Tag:
    uid = 0

    def __init__(self, kw, name, fields):
        Tag.uid += 1
        self.id = Tag.uid
        self.kw = kw
        self.name = name
        self.fields = fields  # list of (fname, ctype) ctype in int,char,arr,bit,ptr
        self.ifield = None
        for f, t in fields:
            if t in ("int", "char", "long", "bit", "uchar"):
                self.ifield = f
                break


class PG:
    def __init__(self, rnd, names=None, collide=0.2):
        self.r = rnd
        self.n = 0
        self.scopes = []
        self.tagscopes = []
        self.collide = collide
        self.names = names or HOT
        self.depth = 0
        self.has_switch_label = False

    # ---- naming ---------------------------------------------------------
    def uid(self):
        self.n += 1
        return self.n

    def pick_name(self, base="v"):
        if self.r.random() < self.collide:
            return self.r.choice(self.names)
        return "%s%d" % (base, self.uid())

    def push(self):
        self.scopes.append({})
        self.tagscopes.append({})

    def pop(self):
        self.scopes.pop()
        self.tagscopes.pop()

    def declare(self, v):
        self.scopes[-1][v.name] = v

    def visible(self):
        seen = {}
        for sc in self.scopes:
            seen.update(sc)
        return seen

    def vars(self, *kinds):
        return [v for v in self.visible().values() if v.kind in kinds]

    # ---- expressions ----------------------------------------------------
    def rvalue(self):
        r = self.r
        pool = [v.rd for v in self.visible().values() if v.rd]
        pool += ["n", "g1", "E1", "GB", "3", "7"]
        return r.choice(pool)

    def lvalue(self):
        pool = [v.wr for v in self.visible().values() if v.wr]
        pool += ["sink"]
        return self.r.choice(pool)

    def expr(self):
        r = self.r
        c = r.random()
        a = self.rvalue()
        if c < 0.3:
            return a
        if c < 0.6:
            return "%s %s %s" % (a, r.choice("+-&|^"), self.rvalue())
        if c < 0.72:
            return "(%s) ? %s : %s" % (a, self.rvalue(), self.rvalue())
        if c < 0.8:
            return "fnx(%s)" % a
        if c < 0.9:
            return "%s * 3" % a
        return "%s << 1" % a

    # ---- tags -----------------------------------------------------------
    def make_fields(self, allow_nested=True):
        r = self.r
        fs = []
        txt = []
        nf = r.randint(1, 4)
        for i in range(nf):
            fn = r.choice(self.names) if r.random() < 0.25 else "f%d" % i
            if any(fn == f for f, _ in fs):
                fn = "f%d_%d" % (i, self.uid())
            k = r.random()
            if k < 0.28:
                fs.append((fn, "int"))
                txt.append("int %s;" % fn)
            elif k < 0.4:
                fs.append((fn, "char"))
                txt.append("char %s;" % fn)
            elif k < 0.46:
                fs.append((fn, "long"))
                txt.append("long %s;" % fn)
            elif k < 0.54:
                fs.append((fn, "arr"))
                txt.append("int %s[2];" % fn)
            elif k < 0.62:
                fs.append((fn, "bit"))
                txt.append("int %s : 3;" % fn)
            elif k < 0.7:
                fs.append((fn, "ptr"))
                txt.append("struct P *%s;" % fn)
            elif k < 0.76:
                fs.append((fn, "uchar"))
                txt.append("unsigned char %s;" % fn)
            elif k < 0.82:
                fs.append((fn, "pp"))
                txt.append("struct P %s;" % fn)
            elif k < 0.9 and allow_nested:
                fs.append((fn, "none"))
                txt.append("struct { int ia; char ib; } %s;" % fn)
            elif k < 0.95 and allow_nested:
                fs.append((fn, "none"))
                txt.append("enum { NK%d = 2 } %s;" % (self.uid(), fn))
            else:
                fs.append((fn, "none"))
                txt.append("union { int ua; char ub[2]; } %s;" % fn)
        if not any(t in ("int", "char", "long", "bit", "uchar") for _, t in fs):
            fs.append(("fi", "int"))
            txt.append("int fi;")
        return fs, txt

    def tag_visible_name(self, name):
        for sc in reversed(self.tagscopes):
            if name in sc:
                return sc[name]
        return None

    # ---- declaration spans ---------------------------------------------
    def struct_span(self, in_for=False):
        r = self.r
        kw = r.choice(["struct", "struct", "union"])
        anon = r.random() < 0.1
        tname = "" if anon else (r.choice(["T", "S", "x", "v", "m"]) if r.random() < 0.3 else "T%d" % self.uid())
        fs, ftxt = self.make_fields()
        if kw == "union":
            pass
        tag = Tag(kw, tname, fs)
        body = "%s%s { %s }" % (kw, (" " + tname) if tname else "", " ".join(ftxt))
        quals = ""
        post = ""
        q = r.random()
        if q < 0.1:
            quals = "const "
        elif q < 0.2:
            quals = "volatile "
        elif q < 0.25:
            quals = "register "
        elif q < 0.28:
            quals = "auto "
        elif q < 0.34:
            quals = "static "
        elif q < 0.4:
            post = " const"
        elif q < 0.45:
            post = " volatile"
        is_const = "const" in quals or "const" in post
        static = "static" in quals
        if in_for:
            quals = quals.replace("static ", "")
            static = False
        form = r.randrange(12) if not in_for else 0
        names = []
        decls = []
        newvars = []
        fi = tag.ifield

        def sv(name):
            return Var(name, "s", tag, rd="%s.%s" % (name, fi) if fi else None,
                       wr=("%s.%s" % (name, fi)) if (fi and not is_const) else None)

        vn = self.pick_name("v")
        initz = " = { 0 }" if (is_const or r.random() < 0.3 or static) else ""
        if form in (0, 1):
            decls.append(vn + initz)
            newvars.append(sv(vn))
        elif form == 2:
            decls.append("%s[3]%s" % (vn, " = { { 0 } }" if (is_const or static) else ""))
            newvars.append(Var(vn, "sa", tag, rd=("%s[1].%s" % (vn, fi)) if fi else None,
                               wr=("%s[1].%s" % (vn, fi)) if (fi and not is_const) else None))
        elif form == 3:
            pn = self.pick_name("p")
            while pn == vn:
                pn = self.pick_name("p")
            decls.append(vn + (" = { 0 }" if (is_const or static) else ""))
            decls.append("*%s = &%s" % (pn, vn))
            newvars.append(sv(vn))
            newvars.append(Var(pn, "sp", tag, rd=("%s->%s" % (pn, fi)) if fi else None,
                               wr=("%s->%s" % (pn, fi)) if (fi and not is_const) else None))
        elif form == 4:
            decls.append("(*fp%d)(int)" % self.uid())
            # a function pointer to int(int): usable
            fpn = "fp%d" % self.n
            newvars.append(Var(fpn, "fp"))
        elif form == 5:
            # VLA of the struct
            vlan = vn
            decls.append("%s[n + 1]" % vlan)
            static = False
            newvars.append(Var(vlan, "sa", tag, rd=("%s[1].%s" % (vlan, fi)) if fi else None,
                               wr=("%s[1].%s" % (vlan, fi)) if (fi and not is_const) else None))
        elif form == 6:
            w = self.pick_name("w")
            while w == vn:
                w = self.pick_name("w")
            decls.append(vn + (" = { 0 }" if (is_const or static) else ""))
            decls.append(w + (" = { 0 }" if (is_const or static) else ""))
            newvars.append(sv(vn))
            newvars.append(sv(w))
        elif form == 7:
            # tag only (no declarator): bind falls back
            pass
        elif form == 8:
            un = self.uid()
            decls.append("*pp%d" % un)
            newvars.append(Var("pp%d" % un, "psq"))
        elif form == 9:
            # sizeof of the tag in an array dimension of a later declarator
            an = self.pick_name("a")
            while an == vn:
                an = self.pick_name("a")
            decls.append(vn + (" = { 0 }" if (is_const or static) else ""))
            decls.append("%s[sizeof(%s)]" % (an, vn))
            newvars.append(sv(vn))
            newvars.append(Var(an, "ia", rd="%s[0]" % an, wr="%s[0]" % an))
            static = False
        elif form == 10:
            decls.append("*%s" % vn)
            newvars.append(Var(vn, "sq"))
        else:
            decls.append(vn + initz)
            newvars.append(sv(vn))
        if in_for:
            if not decls:
                decls = [vn + " = { 0 }"]
                newvars = [sv(vn)]
            else:
                decls = [vn + " = { 0 }"]
                newvars = [sv(vn)]
        if kw == "union" and is_const and any(d.endswith("= { 0 }") for d in decls):
            pass
        txt = "%s%s%s %s;" % (quals, body, post, ", ".join(decls)) if decls else "%s%s%s;" % (quals, body, post)
        if in_for:
            txt = "%s%s%s %s" % (quals, body, post, ", ".join(decls))
        # the tag is visible in this scope from here on
        if tname:
            self.tagscopes[-1][tname] = tag
        return txt, newvars

    def enum_span(self, in_for=False):
        r = self.r
        anon = r.random() < 0.35
        tname = "" if anon else "EN%d" % self.uid()
        ncons = r.randint(1, 4)
        cons = []
        items = []
        val = 0
        for i in range(ncons):
            cn = r.choice(["Q", "A", "B", "x", "m", "v", "w"]) if r.random() < 0.25 else "K%d_%d" % (self.uid(), i)
            if cn in [c for c, _ in cons]:
                cn = "K%d_%d" % (self.uid(), i)
            if r.random() < 0.4:
                val = r.randint(-3, 9)
                if r.random() < 0.3:
                    items.append("%s = %d + %d" % (cn, val - 1, 1))
                elif r.random() < 0.15:
                    items.append("%s = sizeof(int) + %d" % (cn, abs(val)))
                    val = abs(val) + 2
                else:
                    items.append("%s = %d" % (cn, val))
            else:
                items.append(cn)
            cons.append((cn, val))
            val += 1
        body = "enum%s { %s }" % ((" " + tname) if tname else "", ", ".join(items))
        quals = ""
        post = ""
        q = r.random()
        if q < 0.1:
            quals = "const "
        elif q < 0.18:
            quals = "volatile "
        elif q < 0.24:
            quals = "register "
        elif q < 0.3:
            quals = "static "
        elif q < 0.36:
            post = " const"
        if in_for:
            quals = quals.replace("static ", "")
        const = "const" in quals or "const" in post
        vn = self.pick_name("e")
        first = cons[0][0]
        decls = []
        newvars = []
        form = r.randrange(9) if not in_for else 0
        if form in (0, 1):
            decls.append("%s = %s" % (vn, first))
            newvars.append(Var(vn, "i" if not const else "c", rd=vn, wr=None if const else vn))
        elif form == 2:
            decls.append(vn)
            if "static" in quals or const:
                decls[-1] = "%s = %s" % (vn, first)
            newvars.append(Var(vn, "i" if not const else "c", rd=vn, wr=None if const else vn))
        elif form == 3:
            pn = self.pick_name("p")
            while pn == vn:
                pn = self.pick_name("p")
            decls.append("%s = %s" % (vn, first))
            decls.append("*%s = &%s" % (pn, vn))
            newvars.append(Var(vn, "i" if not const else "c", rd=vn, wr=None if const else vn))
            newvars.append(Var(pn, "ip", rd="*%s" % pn, wr=None if const else "*%s" % pn))
        elif form == 4:
            an = self.pick_name("a")
            decls.append("%s[%s]" % (an, "sizeof(int)"))
            newvars.append(Var(an, "ia", rd="%s[1]" % an, wr="%s[1]" % an))
        elif form == 5:
            # dimension from an enumerator of this very span
            big = [c for c, v in cons if v >= 1]
            an = self.pick_name("a")
            if big:
                decls.append("%s[%s + 1]" % (an, big[0]))
                newvars.append(Var(an, "ia", rd="%s[1]" % an, wr="%s[1]" % an))
            else:
                decls.append("%s = %s" % (an, first))
                newvars.append(Var(an, "i", rd=an, wr=an))
        elif form == 6:
            decls.append("%s = %s" % (vn, first))
            w = self.pick_name("w")
            while w == vn:
                w = self.pick_name("w")
            decls.append("%s = %s" % (w, cons[-1][0]))
            newvars.append(Var(vn, "i" if not const else "c", rd=vn, wr=None if const else vn))
            newvars.append(Var(w, "i" if not const else "c", rd=w, wr=None if const else w))
        elif form == 7:
            decls.append("")  # tag only
        else:
            decls.append("%s = %s" % (vn, first))
            newvars.append(Var(vn, "i" if not const else "c", rd=vn, wr=None if const else vn))
        decls = [d for d in decls if d]
        for cn, cv in cons:
            self.declare(Var(cn, "c", rd=cn))
        if decls:
            txt = "%s%s%s %s" % (quals, body, post, ", ".join(decls))
        else:
            txt = "%s%s%s" % (quals, body, post)
        if not in_for:
            txt += ";"
        return txt, newvars

    # ---- statements -----------------------------------------------------
    def use(self):
        r = self.r
        c = r.random()
        vs = list(self.visible().values())
        r.shuffle(vs)
        for v in vs[:6]:
            if v.kind == "i" and r.random() < 0.5:
                if c < 0.3:
                    return "%s = %s;" % (v.name, self.expr())
                if c < 0.5:
                    return "sink += %s;" % v.name
                if c < 0.65:
                    return "%s++;" % v.name
                if c < 0.8:
                    return "{ int *q%d = &%s; *q%d += %s; }" % (self.uid(), v.name, self.n, self.rvalue())
                return "if (%s > %s) sink++;" % (v.name, self.rvalue())
            if v.kind in ("s", "sa") and v.wr and r.random() < 0.6:
                if c < 0.5:
                    return "%s = %s;" % (v.wr, self.expr())
                return "sink += %s;" % v.rd
            if v.kind == "sp" and v.wr and r.random() < 0.7:
                return "%s = %s;" % (v.wr, self.expr())
            if v.kind == "ia" and v.wr and r.random() < 0.7:
                return "%s = %s;" % (v.wr, self.expr())
            if v.kind == "ip" and v.wr and r.random() < 0.7:
                return "%s = %s;" % (v.wr, self.expr())
            if v.kind == "fp":
                return "%s = fnx; sink += %s(%s);" % (v.name, v.name, self.rvalue())
            if v.kind == "c" and v.rd:
                return "sink += %s;" % v.rd
        if c < 0.5:
            return "sink += %s;" % self.rvalue()
        return "%s = %s;" % (self.lvalue(), self.expr())

    def decl_stmt(self, in_for=False):
        r = self.r
        k = r.random()
        if k < 0.42:
            txt, nv = self.struct_span(in_for)
        elif k < 0.8:
            txt, nv = self.enum_span(in_for)
        elif k < 0.9:
            vn = self.pick_name("i")
            txt = "int %s = %s;" % (vn, self.expr())
            nv = [Var(vn, "i", rd=vn, wr=vn)]
        elif k < 0.95:
            vn = self.pick_name("i")
            txt = "int %s[%s];" % (vn, r.choice(["3", "E1", "n + 2", "sizeof(struct P)"]))
            nv = [Var(vn, "ia", rd="%s[1]" % vn, wr="%s[1]" % vn)]
        else:
            vn = self.pick_name("q")
            txt = "int *%s = &sink;" % vn
            nv = [Var(vn, "ip", rd="*%s" % vn, wr="*%s" % vn)]
        for v in nv:
            self.declare(v)
        return txt

    def block(self, depth, nstmts=None):
        r = self.r
        self.push()
        out = ["{"]
        n = nstmts or r.randint(2, 6)
        for _ in range(n):
            c = r.random()
            if c < 0.45:
                out.append(self.decl_stmt())
            elif c < 0.7:
                out.append(self.use())
            elif c < 0.8 and depth < 3:
                out.append(self.block(depth + 1))
            elif c < 0.87 and depth < 3:
                out.append(self.for_stmt(depth))
            elif c < 0.92 and depth < 3:
                out.append(self.switch_stmt(depth))
            elif c < 0.96:
                out.append("if (%s) %s" % (self.rvalue(), self.block(depth + 1, 2) if depth < 3 else self.use()))
            else:
                out.append("while (sink > 100) { sink -= 1; %s }" % self.use())
        out.append("}")
        self.pop()
        return "\n".join(out)

    def for_stmt(self, depth):
        r = self.r
        self.push()
        k = r.random()
        iv = None
        if k < 0.45:
            txt, nv = self.enum_span(True)
            for v in nv:
                self.declare(v)
            iv = [v for v in nv if v.kind == "i"]
            if iv:
                s = "for (%s; %s < %s + 2; %s++) " % (txt, iv[0].name, "n", iv[0].name)
            else:
                s = "for (%s; sink < 5; sink++) " % txt
        elif k < 0.8:
            txt, nv = self.struct_span(True)
            for v in nv:
                self.declare(v)
            sv = [v for v in nv if v.kind == "s" and v.wr]
            if sv:
                s = "for (%s; %s < n + 2; %s++) " % (txt, sv[0].wr, sv[0].wr)
            else:
                s = "for (%s; sink < 5; sink++) " % txt
        else:
            vn = self.pick_name("i")
            s = "for (int %s = 0; %s < 3; %s++) " % (vn, vn, vn)
            self.declare(Var(vn, "i", rd=vn, wr=vn))
        body = self.block(depth + 1, r.randint(1, 4))
        self.pop()
        return s + body

    def switch_stmt(self, depth):
        r = self.r
        self.push()
        out = ["switch (n % 3) {"]
        if r.random() < 0.5:
            out.append(self.decl_stmt())
        out.append("case 0:")
        if r.random() < 0.7:
            out.append(self.block(depth + 1, 3))
        else:
            out.append(self.decl_stmt() if False else self.use())
        out.append("break;")
        out.append("case 1:")
        out.append(self.use())
        out.append("default:")
        out.append(self.use())
        out.append("}")
        self.pop()
        return "\n".join(out)

    def function(self, name="main"):
        self.scopes = []
        self.tagscopes = []
        self.push()
        self.declare(Var("n", "i", rd="n", wr="n"))
        self.declare(Var("g1", "i", rd="g1", wr="g1"))
        body = self.block(0, self.r.randint(3, 8))
        self.pop()
        return "int %s(int n)\n%s\n" % (name, body)


def prog_rb(rnd):
    pg = PG(rnd, collide=rnd.choice([0.05, 0.2, 0.5]))
    nf = rnd.randint(1, 3)
    fns = []
    for i in range(nf):
        fns.append(pg.function("f%d" % i))
    mainb = "int main(int n)\n{\n" + "".join("sink += f%d(n + %d);\n" % (i, i) for i in range(nf)) + "return sink;\n}\n"
    return HDR + "\n".join(fns) + mainb


def main():
    out = Path(sys.argv[1])
    fam = sys.argv[2]
    count = int(sys.argv[3])
    seed = int(sys.argv[4])
    out.mkdir(parents=True, exist_ok=True)
    import gen_fam
    fn = gen_fam.FAMILIES[fam] if fam in gen_fam.FAMILIES else None
    for i in range(count):
        rnd = random.Random(seed * 100003 + i)
        Tag.uid = 0
        if fam == "rb":
            src = prog_rb(rnd)
        else:
            src = fn(rnd, i)
        (out / ("%s%04d.c" % (fam, i))).write_text(src)


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main()
