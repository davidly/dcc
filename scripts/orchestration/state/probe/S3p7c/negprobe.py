#!/usr/bin/env python3
"""negprobe.py: tiny programs around `*&x` (valid, invalid, error-path) compiled by the parent and by P1 in plain and -gline mode.
Writes neg/nNN.c, prints one row per program: rc and stderr/mac equality. A row that says `err DIFF` or `rc DIFF` is a
changed diagnostic or return code. Usage: negprobe.py [--hosts-ok]   (single-file probes only; ~45 programs x 2 compilers)"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'neg')
BASE = '/home/dave/dcc-wt/s3p7c-base'
P1 = os.environ.get('P1TREE', '/home/dave/dcc-wt/s3p7c')

PRE = '#include <stdio.h>\n#include <stdint.h>\n#include <stdarg.h>\nint32_t g;\nint32_t ga[4];\n'
CASES = [
    # (name, note, body of a program; main is appended unless it contains "int main")
    ('reg1', 'register object: &x must still diagnose',
     'int main(void) { register int16_t r = 1; int16_t t = *&r; printf("%d\\n", t); return 0; }'),
    ('reg2', 'register param',
     'static int16_t f(register int16_t r) { return *&r; }\nint main(void) { printf("%d\\n", f(2)); return 0; }'),
    ('reg3', 'register, address of deref of address',
     'int main(void) { register int16_t r = 1; int16_t *p = &*&r; printf("%d\\n", *p); return 0; }'),
    ('reg4', 'register, assignment through *&',
     'int main(void) { register int16_t r = 1; *&r = 3; printf("%d\\n", r); return 0; }'),
    ('cst1', 'assign to const through *&',
     'int main(void) { const int16_t c = 5; *&c = 1; printf("%d\\n", c); return 0; }'),
    ('cst2', 'increment const through *&',
     'int main(void) { const int16_t c = 5; (*&c)++; printf("%d\\n", c); return 0; }'),
    ('cst3', 'compound assign const through *&',
     'int main(void) { const int16_t c = 5; (*&c) += 2; printf("%d\\n", c); return 0; }'),
    ('lit1', '*&5', 'int main(void) { int16_t t = *&5; printf("%d\\n", t); return 0; }'),
    ('lit2', '&*&5', 'int main(void) { int16_t *t = &*&5; return t == 0; }'),
    ('rv1', '*&(a+b)', 'int main(void) { int16_t a = 1, b = 2; int16_t t = *&(a + b); printf("%d\\n", t); return 0; }'),
    ('enm1', 'enum constant', 'enum { A = 3 };\nint main(void) { int16_t t = *&A; printf("%d\\n", t); return 0; }'),
    ('und1', 'undeclared', 'int main(void) { int16_t t = *&nothere; printf("%d\\n", t); return 0; }'),
    ('und2', 'undeclared in sizeof', 'int main(void) { printf("%d\\n", (int)sizeof(*&nothere)); return 0; }'),
    ('asg1', '&*&x = 1 (not an lvalue)', 'int main(void) { int16_t x = 1; &*&x = 1; return 0; }'),
    ('asg2', '*&x = (missing rhs)', 'int main(void) { int16_t x = 1; *&x = ; return x; }'),
    ('asg3', 'assign to array through *&', 'int main(void) { int16_t a[3] = {1,2,3}; *&a = 0; return a[0]; }'),
    ('gin1', 'static init from *&global (not constant)',
     'static int32_t h = *&g;\nint main(void) { printf("%ld\\n", (long)h); return 0; }'),
    ('gin2', 'static init: &*&global is constant',
     'static int32_t *h = &*&g;\nint main(void) { printf("%d\\n", h == &g); return 0; }'),
    ('gin3', 'static init: *&array[0]', 'static int32_t h = *&ga[1];\nint main(void) { printf("%ld\\n", (long)h); return 0; }'),
    ('gin4', 'static local init from *&global',
     'int main(void) { static int32_t h = *&g; printf("%ld\\n", (long)h); return 0; }'),
    ('gin5', 'static local init from *&local',
     'int main(void) { int32_t l = 2; static int32_t h = *&l; printf("%ld\\n", (long)h); return 0; }'),
    ('cas1', 'case label *&x', 'int main(void) { int16_t x = 1; switch (x) { case *&x: return 1; } return 0; }'),
    ('cas2', 'case label *&const', 'int main(void) { const int16_t c = 1; int16_t x = 1; switch (x) { case *&c: return 1; } return 0; }'),
    ('arr1', 'array dimension *&n (global)', 'int32_t n = 3;\nint32_t arr[*&n];\nint main(void) { return 0; }'),
    ('arr2', 'array dimension *&n (VLA)', 'int main(void) { int16_t n = 3; int16_t arr[*&n]; arr[2] = 4; printf("%d %d\\n", arr[2], (int)sizeof(arr)); return 0; }'),
    ('sa1', '_Static_assert *&c', 'static const int c = 1;\n_Static_assert(*&c, "x");\nint main(void) { return 0; }'),
    ('bf1', 'bit-field width *&c', 'static const int c = 2;\nstruct S { unsigned f : *&c; };\nint main(void) { return 0; }'),
    ('vas1', 'va_start second argument *&last (parent: error)',
     'static int32_t f(const char *tag, ...) { va_list ap; int32_t s = 0; va_start(ap, *&tag); s += va_arg(ap, int); va_end(ap); return s; }\nint main(void) { printf("%ld\\n", (long)f("a", 3)); return 0; }'),
    ('vas2', 'va_start second argument (*&last)',
     'static int32_t f(const char *tag, ...) { va_list ap; int32_t s = 0; va_start(ap, (*&tag)); s += va_arg(ap, int); va_end(ap); return s; }\nint main(void) { printf("%ld\\n", (long)f("a", 3)); return 0; }'),
    ('vas3', 'va_start second argument (tag) (parent: accepted)',
     'static int32_t f(const char *tag, ...) { va_list ap; int32_t s = 0; va_start(ap, (tag)); s += va_arg(ap, int); va_end(ap); return s; }\nint main(void) { printf("%ld\\n", (long)f("a", 3)); return 0; }'),
    ('vas4', 'va_start second argument not the last named parameter',
     'static int32_t f(const char *tag, int n, ...) { va_list ap; int32_t s = 0; va_start(ap, *&tag); s += va_arg(ap, int); va_end(ap); return s + n; }\nint main(void) { printf("%ld\\n", (long)f("a", 1, 3)); return 0; }'),
    ('vac1', 'va_copy with *&', 'static int32_t f(int n, ...) { va_list a, b; int32_t s; va_start(a, n); va_copy(b, a); s = va_arg(*&b, int); va_end(a); va_end(b); return s; }\nint main(void) { printf("%ld\\n", (long)f(1, 3)); return 0; }'),
    ('fn1', 'function name through *&', 'static int16_t f(int16_t v) { return v; }\nint main(void) { printf("%d\\n", (*&f)(4)); return 0; }'),
    ('fn2', 'function pointer variable through *&',
     'static int16_t f(int16_t v) { return v; }\nint main(void) { int16_t (*fp)(int16_t) = f; printf("%d\\n", (*&fp)(4)); return 0; }'),
    ('fn3', 'function pointer variable *&fp read', 'static int16_t f(int16_t v) { return v; }\nint main(void) { int16_t (*fp)(int16_t) = f; int16_t (*q)(int16_t) = *&fp; printf("%d\\n", q(5)); return 0; }'),
    ('st1', 'struct through *&', 'struct S { int16_t a; int16_t b; };\nint main(void) { struct S s = {1, 2}; (*&s).b = 5; printf("%d %d\\n", s.a, s.b); return 0; }'),
    ('st2', 'struct copy through *&', 'struct S { int16_t a; int16_t b; };\nint main(void) { struct S s = {1, 2}, t; t = *&s; printf("%d %d\\n", t.a, t.b); return 0; }'),
    ('un1', 'union through *&', 'union U { int16_t a; int8_t b; };\nint main(void) { union U u; u.a = 258; printf("%d\\n", (*&u).b); return 0; }'),
    ('ar1', 'array through *&: sizeof', 'int main(void) { int16_t a[3] = {1,2,3}; printf("%d %d\\n", (int)sizeof(*&a), (*&a)[1]); return 0; }'),
    ('ar2', 'array through *&: decay', 'int main(void) { int16_t a[3] = {1,2,3}; int16_t *p = *&a; printf("%d\\n", p[2]); return 0; }'),
    ('pp1', 'pointer-to-pointer *&pp', 'int main(void) { int16_t v = 3; int16_t *p = &v; int16_t **pp = &p; printf("%d\\n", **&pp == 3); return 0; }'),
    ('mix1', 'x also has its address taken elsewhere', 'int main(void) { int16_t x = 1; int16_t *p = &x; *&x = 7; printf("%d\\n", *p); return 0; }'),
    ('vol1', 'volatile read/write through *&', 'int main(void) { volatile int16_t v = 1; *&v = 2; (*&v)++; printf("%d\\n", *&v); return 0; }'),
    ('nst1', 'nested for-init local', 'int main(void) { int16_t s = 0; for (int16_t i = 0; i < 4; i++) s += *&i; printf("%d\\n", s); return 0; }'),
    ('tdf1', 'typedef name', 'typedef int16_t T;\nint main(void) { int16_t t = *&T; return t; }'),
    ('lbl1', 'label name', 'int main(void) { L: ; int16_t t = *&L; return t; }'),
    ('str1', 'string literal', 'int main(void) { char c = *&"a"; printf("%d\\n", c); return 0; }'),
    ('shd1', 'shadowed global/local', 'int main(void) { int16_t g = 4; { int32_t g2 = *&g; printf("%ld\\n", (long)g2); } return 0; }'),
    ('dbl1', 'double-deref pair *&*&x', 'int main(void) { int16_t x = 4; printf("%d\\n", *&*&x); return 0; }'),
    ('ptr1', '&*&x compared with &x', 'int main(void) { int16_t x = 4; printf("%d\\n", &*&x == &x); return 0; }'),
    ('flt1', 'float', 'int main(void) { float f = 1.5f; *&f = *&f + 1.0f; printf("%d\\n", (int)(*&f * 2)); return 0; }'),
    ('prm1', 'parameter read/write', 'static int16_t f(int16_t a, uint8_t b) { *&a += *&b; (*&b)++; return a + b; }\nint main(void) { printf("%d\\n", f(3, 4)); return 0; }'),
    ('sz1', 'sizeof forms', 'int main(void) { int32_t l = 0; int8_t c = 0; printf("%d %d %d\\n", (int)sizeof(*&l), (int)sizeof(*&c), (int)sizeof(&*&l)); return 0; }'),
]


def run(tree, path, opts):
    out = os.path.join(OUT, 'w')
    os.makedirs(out, exist_ok=True)
    mac = os.path.join(out, 'x.mac')
    if os.path.exists(mac):
        os.remove(mac)
    p = subprocess.run(['timeout', '-k', '5', '60', os.path.join(tree, 'dcc'), '-I.', '-I' + OUT] + opts + [path, '-o', mac],
                       cwd=tree, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    body = open(mac).read().split('\n', 1)[1] if os.path.exists(mac) else ''
    return p.returncode, p.stderr, body


def main():
    os.makedirs(OUT, exist_ok=True)
    bad = 0
    for name, note, body in CASES:
        path = os.path.join(OUT, 'n%s.c' % name)
        with open(path, 'w') as f:
            f.write(PRE + body + '\n')
        row = []
        for opts in ([], ['-gline']):
            rb, eb, mb = run(BASE, path, opts)
            rp, ep, mp = run(P1, path, opts)
            row.append('rc %d/%d%s err %s mac %s' % (rb, rp, ' RCDIFF' if rb != rp else '', 'same' if eb == ep else 'ERRDIFF',
                                                      'same' if mb == mp else 'diff'))
            if rb != rp or eb != ep:
                bad += 1
                row.append('\n      base: ' + eb.strip().replace('\n', ' | ')[:240] + '\n      p1:   ' + ep.strip().replace('\n', ' | ')[:240])
        print('%-5s %-52s %s' % (name, note[:52], '  ||  '.join(row)))
    print('NEG-DIFFS', bad)


main()
