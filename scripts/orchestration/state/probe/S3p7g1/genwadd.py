#!/usr/bin/env python3
"""genwadd.py <outdir> [programs] [seed]

Programs for oraclesplit (clang under ASan/UBSan against dcc under ntvcm) that exercise a 16 -> 32-bit
widening as the right operand of a 32-bit add: the left operand is a product, a product by a constant, a
shift, a call result or an earlier sum, the right operand is a u8/i8/char/u16/i16 parameter, array element,
struct member or mutated copy. Each shape is a function-scope (fs_) and a nested-block (bs_) twin whose
hashes are printed side by side; the inputs include 65535, 32767, -32768 and -1, so a wrong zero or sign
extension changes the output. No undefined behaviour on a 32-bit-int host or on dcc's 16-bit int: every
operand is cast to the 32-bit type first, signed sums stay inside 32 bits, left shifts are unsigned only.
"""
import os
import random
import sys

BITS = {"uint8_t": 8, "int8_t": 8, "char": 8, "uint16_t": 16, "int16_t": 16}
SIGNED = {"int8_t", "char", "int16_t"}
TABLE = {"uint8_t": "{ 0, 1, 2, 127, 128, 200, 254, 255 }",
         "int8_t": "{ 0, 1, -1, 126, 127, -127, -128, -2 }",
         "char": "{ 0, 1, -1, 126, 127, -127, -128, -2 }",
         "uint16_t": "{ 0, 1, 255, 256, 1000, 40000, 65534, 65535 }",
         "int16_t": "{ 0, -1, 1, -32768, 32767, -255, 300, -12345 }"}
RIGHT = ["uint8_t", "int8_t", "char", "uint16_t", "int16_t", "uint16_t", "int16_t"]
LEFT = ["uint16_t", "int16_t", "uint8_t", "uint16_t", "int16_t"]


def scope(kind, body):
    return "{ %s }" % body if kind == "fs" else "{ { %s } }" % body


class Program:
    def __init__(self, rnd):
        self.rnd = rnd
        self.funcs = []
        self.drives = []
        self.tables = {}
        self.index = 0

    def table(self, ctype):
        name = "t_" + ctype
        self.tables[name] = "static const %s %s[8] = %s;" % (ctype, name, TABLE[ctype])
        return name

    def array(self, ctype):
        name = "a_" + ctype
        self.tables[name] = "static %s %s[8] = %s;" % (ctype, name, TABLE[ctype])
        return name

    def shape(self):
        rnd = self.rnd
        self.index += 1
        name = "w%d" % self.index
        t32 = rnd.choice(["uint32_t", "uint32_t", "int32_t"])
        la = rnd.choice(LEFT)
        lb = rnd.choice(LEFT)
        rt = rnd.choice(RIGHT)
        left_kind = rnd.choice(["mul2", "mulk", "shl", "call", "chain"])
        if t32 == "int32_t":
            if left_kind == "shl":
                left_kind = "mulk"
            if left_kind in ("mul2", "chain"):
                # two 16-bit factors stay inside 31 bits only when both are signed 16-bit or 8-bit
                la = rnd.choice(["int16_t", "uint8_t"])
                lb = rnd.choice(["int16_t", "uint8_t"])
        k = rnd.choice([3, 10, 77, 100, 1000])
        j = rnd.choice([0, 5, 12345])
        decl = ""
        if left_kind == "mul2":
            left = "(%s)a * (%s)b" % (t32, t32)
        elif left_kind == "mulk":
            left = "(%s)a * %d%s" % (t32, k, "UL" if t32 == "uint32_t" else "L")
        elif left_kind == "shl":
            left = "((%s)a << %d)" % (t32, rnd.choice([1, 3, 8]))
        elif left_kind == "call":
            helper = "lf%d" % self.index
            self.funcs.append("static %s %s(%s x)\n{\n    return (%s)x * %d%s + %d%s;\n}\n" %
                              (t32, helper, la, t32, k, "UL" if t32 == "uint32_t" else "L", j,
                               "UL" if t32 == "uint32_t" else "L"))
            left = "%s(a)" % helper
        else:
            left = "(%s)a + (%s)b" % (t32, t32)
        form = rnd.choice(["param", "elem", "member", "mutated"])
        if form == "mutated" and rt in SIGNED:
            form = "param"
        if form == "param":
            right = "r"
        elif form == "elem":
            right = "%s[i & 7]" % self.array(rt)
        elif form == "member":
            decl = "struct { %s f; } s; s.f = r;" % rt
            right = "s.f"
        else:
            decl = "%s t = r; t += %d;" % (rt, rnd.choice([1, 7, 300]) if BITS[rt] == 16 else rnd.choice([1, 7, 100]))
            right = "t"
        expr = "%s + (%s)%s" % (left, t32, right)
        if rnd.random() < 0.25:
            expr = "(%s) + (%s)b" % (expr, t32) if t32 == "uint32_t" or left_kind not in ("mul2", "chain") else expr
        params = "%s a, %s b, %s r, uint16_t i" % (la, lb, rt)
        for kind in ("fs", "bs"):
            self.funcs.append("static %s %s_%s(%s) %s" % (t32, kind, name, params,
                                                       scope(kind, "%s return %s;" % (decl, expr))))
        ta, tb, tr = self.table(la), self.table(lb), self.table(rt)
        lines = ["    { uint32_t ha = 1, hb = 1; int i;", "      for (i = 0; i < 8; ++i) {"]
        args = "%s[i], %s[(i + 1) & 7], %s[(i + 3) & 7], (uint16_t)(i + 5)" % (ta, tb, tr)
        for kind, h in (("fs", "ha"), ("bs", "hb")):
            lines.append("          %s = %s * 31UL + (uint32_t)%s_%s(%s);" % (h, h, kind, name, args))
        lines.append("      } report(\"%s\", ha, hb); }" % name)
        self.drives.append("\n".join(lines))

    def text(self, seed):
        out = ["/* genwadd seed %s */" % seed, "#include <stdint.h>", "#include <stdio.h>", ""]
        out += list(self.tables.values()) + [""]
        out.append("static void report(const char *name, uint32_t a, uint32_t b)\n{\n"
                   "    printf(\"%s %lu %lu%s\\n\", name, (unsigned long)a, (unsigned long)b,\n"
                   "           a == b ? \"\" : \" MISMATCH\");\n}\n")
        out += self.funcs
        out.append("\nint main(void)\n{")
        out += self.drives
        out.append("    return 0;\n}")
        return "\n".join(out) + "\n"


def main():
    outdir = sys.argv[1]
    programs = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    os.makedirs(outdir, exist_ok=True)
    for n in range(programs):
        rnd = random.Random(seed * 100003 + n)
        program = Program(rnd)
        for _ in range(rnd.randint(8, 14)):
            program.shape()
        with open(os.path.join(outdir, "wa%03d.c" % n), "w") as handle:
            handle.write(program.text(seed * 100003 + n))


if __name__ == "__main__":
    main()
