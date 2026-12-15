#!/usr/bin/env python3
"""genconv.py <outdir> [programs] [seed]

Conversion-heavy programs for oraclesplit (clang under ASan/UBSan against dcc under ntvcm): u8/i8/u16/i16
values with wrapping byte arithmetic (t++, t += K), widened into indirect stores, shift counts, binary
operands, returns and u8-style loop counters, each as a function-scope and a nested-block twin whose hashes
are printed side by side. Every program is free of undefined behaviour on a 32-bit-int host and on dcc's
16-bit int: arithmetic is cast to a fixed-width type before it is used, left shifts are unsigned only,
signed division and 16-bit unsigned multiplication are avoided.
"""
import os
import random
import sys

NARROW = ["uint8_t", "int8_t", "uint16_t", "int16_t"]
BITS = {"uint8_t": 8, "int8_t": 8, "uint16_t": 16, "int16_t": 16, "uint32_t": 32, "int32_t": 32}
SIGNED = {"int8_t", "int16_t", "int32_t"}
TABLE = {"uint8_t": "{ 0, 1, 2, 127, 128, 200, 254, 255 }", "int8_t": "{ 0, 1, -1, 126, 127, -127, -128, -2 }",
         "uint16_t": "{ 0, 1, 255, 256, 1000, 40000, 65534, 65535 }",
         "int16_t": "{ 0, 1, -1, 255, -256, 300, 32767, -32768 }",
         "uint32_t": "{ 0UL, 1UL, 65535UL, 65536UL, 305419896UL, 2147483647UL, 3000000000UL, 4294967295UL }",
         "int32_t": "{ 0L, 1L, -1L, 65535L, -65536L, 305419896L, 2147483647L, -2147483647L }"}


def mutation(rnd, ctype):
    k = rnd.choice([1, 3, 7, 100, 250]) if BITS[ctype] == 8 else rnd.choice([1, 3, 7, 300, 40000 % 32768])
    options = ["", "t++;", "t--;", "t += %d;" % k, "t -= %d;" % k, "t ^= %d;" % k, "t >>= 1;"]
    if ctype not in SIGNED:
        options.append("t <<= 1;")
    return rnd.choice(options)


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

    def new(self, prefix):
        self.index += 1
        return "%s%d" % (prefix, self.index)

    def twin(self, name, ret, params, body):
        for kind in ("fs", "bs"):
            self.funcs.append("static %s %s_%s(%s) %s" % (ret, kind, name, params, scope(kind, body)))

    def hashes(self, name, ret, argsfn):
        lines = ["    { uint32_t ha = 1, hb = 1; int i;", "      for (i = 0; i < 8; ++i) {"]
        for kind, h in (("fs", "ha"), ("bs", "hb")):
            lines.append("          %s = %s * 31UL + (uint32_t)(%s)%s_%s(%s);" % (h, h, ret, kind, name, argsfn))
        lines.append("      } report(\"%s\", ha, hb); }" % name)
        self.drives.append("\n".join(lines))

    def store(self):
        n = self.rnd.choice(NARROW)
        d = self.rnd.choice([t for t in ("uint16_t", "int16_t", "uint32_t", "int32_t") if BITS[t] > BITS[n]])
        name = self.new("st")
        target = self.rnd.choice(["*p", "p[1]", "*p = t; p[1]"])
        self.twin(name, "void", "%s *p, %s v" % (d, n), "%s t = v; %s %s = t;" % (n, mutation(self.rnd, n), target))
        tab = self.table(n)
        lines = ["    { uint32_t ha = 1, hb = 1; int i;", "      for (i = 0; i < 8; ++i) {",
                 "          %s a[2], b[2];" % d,
                 "          a[0] = a[1] = b[0] = b[1] = (%s)0x5a5a;" % d,
                 "          fs_%s(a, %s[i]); bs_%s(b, %s[i]);" % (name, tab, name, tab),
                 "          ha = ha * 31UL + (uint32_t)a[0] + 3UL * (uint32_t)a[1];",
                 "          hb = hb * 31UL + (uint32_t)b[0] + 3UL * (uint32_t)b[1];",
                 "      } report(\"%s\", ha, hb); }" % name]
        self.drives.append("\n".join(lines))

    def shift(self):
        x = self.rnd.choice(["uint8_t", "uint16_t", "uint32_t"])
        c = self.rnd.choice(["uint8_t", "int8_t", "uint16_t", "int16_t", "uint32_t", "int32_t"])
        op = self.rnd.choice(["<<", ">>"])
        name = self.new("sh")
        self.twin(name, x, "%s x, %s c" % (x, c), "%s k = c; k -= 6; return (%s)(x %s k);" % (c, x, op))
        self.hashes(name, x, "(%s)%s[i], (%s)t_cnt[(i + 3) & 7]" % (x, self.table(x), c))

    def binary(self):
        n = self.rnd.choice(NARROW)
        w = self.rnd.choice(["uint16_t", "uint32_t"])
        ops = ["+", "-", "&", "|", "^", "<", "==", "/", "%"] + ([] if w == "uint16_t" else ["*"])
        op = self.rnd.choice(ops)
        name = self.new("bn")
        if op in ("/", "%"):
            expr = "(%s)((%s)t %s (%s)(b | 1))" % (w, w, op, w)
        elif op in ("<", "=="):
            expr = "((%s)t %s b ? (%s)1 : (%s)2)" % (w, op, w, w)
        else:
            expr = "(%s)((%s)t %s b)" % (w, w, op)
        self.twin(name, w, "%s a, %s b" % (n, w), "%s t = a; %s return %s;" % (n, mutation(self.rnd, n), expr))
        self.hashes(name, w, "(%s)%s[i], (%s)%s[(i + 3) & 7]" % (n, self.table(n), w, self.table(w)))

    def narrow_binary(self):
        n = self.rnd.choice(["uint8_t", "int8_t"])
        op = self.rnd.choice(["+", "-", "*", "&", "|", "^"])
        r = self.rnd.choice(["uint16_t", "int16_t"])
        name = self.new("nb")
        self.twin(name, r, "%s a, %s b" % (n, n),
                  "%s t = a; %s return (%s)(t %s b);" % (n, mutation(self.rnd, n), r, op))
        tab = self.table(n)
        self.hashes(name, r, "%s[i], %s[(i + 3) & 7]" % (tab, tab))

    def ret(self):
        n = self.rnd.choice(["uint8_t", "int8_t"])
        r = self.rnd.choice(["uint16_t", "int16_t"])
        name = self.new("rt")
        self.twin(name, r, "%s a" % n, "%s t = a; %s return t;" % (n, mutation(self.rnd, n)))
        self.hashes(name, r, "%s[i]" % self.table(n))

    def loop(self):
        n = self.rnd.choice(["uint8_t", "int8_t", "uint16_t"])
        top = {"uint8_t": 255, "int8_t": 127, "uint16_t": 65535}[n]
        low = {"uint8_t": 0, "int8_t": -128, "uint16_t": 0}[n]
        start = top - self.rnd.randint(0, 4)
        steps = self.rnd.randint(top - start + 2, top - start + 8)
        stop = low + steps - (top - start) - 1
        acc = self.rnd.choice(["(uint32_t)(int32_t)n", "(uint32_t)(int32_t)n * 3UL", "(uint32_t)(uint16_t)(n << 1)"
                               if n == "uint8_t" else "(uint32_t)(int32_t)n + 1UL"])
        name = self.new("lp")
        self.twin(name, "uint32_t", "void",
                  "uint32_t r = 0; %s n = %d; while (n != %d) { r += %s; n++; } return r;" % (n, start, stop, acc))
        self.drives.append("    report(\"%s\", fs_%s(), bs_%s());" % (name, name, name))

    def render(self, title):
        out = ["#include <stdint.h>", "#include <stdio.h>", "",
               "static const uint8_t t_cnt[8] = { 6, 7, 8, 9, 10, 11, 12, 13 };"]
        out.extend(self.tables.values())
        out.append("""
static void report(const char *name, uint32_t a, uint32_t b)
{
    printf("%s %lu %lu%s\\n", name, (unsigned long)a, (unsigned long)b, a == b ? "" : " MISMATCH");
}
""")
        out.extend(self.funcs)
        out.append("\nint main(void)\n{")
        out.extend(self.drives)
        out.append("    return 0;\n}")
        return "\n".join(out) + "\n"


def main():
    outdir = sys.argv[1]
    programs = int(sys.argv[2]) if len(sys.argv) > 2 else 40
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    os.makedirs(outdir, exist_ok=True)
    for number in range(programs):
        rnd = random.Random(seed * 100003 + number)
        program = Program(rnd)
        kinds = [program.store, program.shift, program.binary, program.narrow_binary, program.ret, program.loop]
        for _ in range(rnd.randint(8, 14)):
            rnd.choice(kinds)()
        with open(os.path.join(outdir, "cv%03d.c" % number), "w") as handle:
            handle.write(program.render("cv%03d" % number))


if __name__ == "__main__":
    main()
