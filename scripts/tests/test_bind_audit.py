from pathlib import Path
import os
import re
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
DCC = ROOT / "dcc"

SHADOW = """\
int printf(const char *, ...);
int main(int argc, char **argv)
{
    int n = argc + 3;
    {
        int a[] = {1, 2, 3};
        const int k = 5;
        register int i, j;
        static int s = 7;
        static char buf[] = "hi";
        int *p, q[2][3];
        for (i = 0; i < 3; i++) { int a = i; j = a + k; s += j; }
        printf("%d %d %d\\n", a[1], s, (int)sizeof q + buf[0] + n);
        switch (n) { case 4: { int e = 1; s += e; } default: ; }
    }
    return 0;
}
"""

VLA = """\
int printf(const char *, ...);
int main(int argc, char **argv)
{
    int n = argc + 3;
    { int vla[n]; vla[0] = 1; printf("%d\\n", vla[0] + (int)sizeof(vla)); }
    return 0;
}
"""

INLINE_CALLS = """\
int printf(const char *, ...);
static int inl(int a) { int t[4]; int i; for (i = 0; i < 4; i++) t[i] = a + i; return t[3]; }
int main(void)
{
    { int x = inl(1); int y = inl(2); printf("%d\\n", x + y); }
    { int z = 0, w[2]; for (int q = 0; q < 2; q++) { w[q] = q; z += w[q]; } printf("%d\\n", z); }
    return 0;
}
"""

EXTERN_AND_FUNCTION = """\
int ext1;
int fd(int x) { return x; }
int main(void)
{
    { int (*pa)[4]; int arr[4]; extern int ext1; int fd(int); pa = &arr; (*pa)[0] = 1; ext1 = fd(arr[0]); }
    return 0;
}
"""

REENTRY_LABEL = """\
int g;
int main(void)
{
    goto in;
    {
        int b;
in:
        b = 3;
        g = b;
    }
    return g;
}
"""

INLINE_BODY = """\
struct V { int esize; void *v; };
struct V var[4];
static inline void var_set(int vi, int idx, int val)
{
    struct V *vp = &var[vi];
    if (vp->esize == 1) ((signed char *)vp->v)[idx] = (signed char)val;
    else ((int *)vp->v)[idx] = val;
}
int main(void)
{
    int a = 1;
    while (a < 3) {
        var_set(a, 0, a);
        {
            int b = 3;
            a += b;
        }
    }
    return a;
}
"""


PROBE_FRAME = """\
struct S { int a, b, c; };
struct S mk(int x);
int printf(const char *, ...);
int main(void)
{
    {
        int t[10];
        register int i;
        for (i = 0; i < 10; i++) t[i] = i;
        {
            struct S s = mk(t[3]);
            printf("%d\\n", s.b + mk(t[4]).c);
        }
    }
    return 0;
}
struct S mk(int x) { struct S r; r.a = x; r.b = x + 1; r.c = x + 2; return r; }
"""

# Tags first named inside a block, and shapes where a tag's id differs between
# the build and the replay.
TAG_SHAPES = {
    "first_mention": "int main(void){ { struct Foo *p; p = 0; return p != 0; } }\n",
    "defined_later": ("int main(void){ { struct Foo *p; p = 0; return p != 0; } }\n"
                      "struct Foo { int a; };\n"),
    "for_body": ("int main(void){ int i, r = 0; for (i = 0; i < 2; i++) "
                 "{ struct Q *q = 0; r += q == 0; } return r; }\n"),
    "for_init": ("int main(void){ int r = 0; for (struct Q *q = 0, **qq = &q; "
                 "q == 0 && r < 2; r++) { r += *qq == q; } return r; }\n"),
    "switch": ("int main(int c){ switch (c) { case 0: { struct A *a = 0; return !a; } "
               "default: { struct A *b = 0; struct B *d = 0; return !b + !d; } } }\n"),
    "two_new_tags": "int main(void){ { struct A *a; struct B *b; a = 0; b = 0; return !a + !b; } }\n",
    "shadow": ("struct T { int x; };\nint main(void){ struct T o; o.x = 1; "
               "{ struct T { char c; } i; struct T *p = &i; i.c = 2; o.x += p->c; "
               "{ struct U *u = 0; o.x += !u; } } return o.x; }\n"),
    "anonymous_member": ("int main(void){ { struct { int a; union { char b; int c; }; } s; "
                         "struct { int *p; } t; int z[2]; int *q = z; s.a = 1; s.c = 2; "
                         "t.p = &s.a; return *t.p + s.c + *q; } }\n"),
    "block_enum": ("int main(void){ { enum E { A1, B1 = 5 } e = B1; enum E *pe = &e; "
                   "int a[B1]; a[0] = *pe; return a[0] + A1; } }\n"),
    "typedef_array": ("typedef int V3[3];\nint cb(int x){return x;}\nint main(void){ { V3 v, w[2]; "
                      "int (*fv[2])(int); v[0] = 1; w[1][0] = 2; fv[0] = cb; "
                      "return v[0] + w[1][0] + fv[0](1); } }\n"),
}

# A tag named again after its first mention, where the passes file different
# entries for the one tag, and loop-body definitions that shadow a for-init tag.
TAG_REMENTION_SHAPES = {
    "twice_in_block": ("int main(void){ { struct Foo *p; struct Foo *q; p=0; q=p; "
                       "return q!=0; } }\n"),
    "outer_then_nested": ("int main(void){ { struct Foo *p; { struct Foo *q; struct Foo **qq; "
                          "q = 0; qq = &q; p = q; } return p != 0; } }\n"),
    "sizeof_then_nested": ("int main(void){ int r = 0; { struct Baz *z; "
                           "r += (int)sizeof(struct Baz *); { struct Baz *w = z; r += w != 0; } } "
                           "return r; }\n"),
    "sizeof_initializer": ("int main(void){ int r = 0; { int n = (int)sizeof(struct Baz *); "
                           "struct Baz *z; z = 0; r += n + (z != 0); } return r; }\n"),
    "cast_initializer": ("int main(void){ int r = 0; { void *v = (struct Baz *)0; "
                         "struct Baz *z; z = v; r += z != 0; } return r; }\n"),
    "union_enum": ("int main(void){ int r = 0; { union U *u; enum E *e; union U *v; enum E *f; "
                   "u = 0; v = u; e = 0; f = e; r += !v + !f; } return r; }\n"),
    "for_init_body_defines": ("int sink;\nint main(void){ for (struct Tc *v = 0; sink < 3; sink++) "
                              "{ struct Tc { int a; } o; struct Tc *p = &o; o.a = 1; sink += p->a; } "
                              "return sink; }\n"),
    "nested_for_body_defines": ("int sink;\nint main(void){ for (struct Tc *v = 0; sink < 3; sink++) "
                                "{ for (struct Tc *w = 0; sink < 3; sink++) { struct Tc { int a; } o; "
                                "struct Tc *p = &o; struct Ta *x; struct Ta *y; x = 0; y = x; "
                                "o.a = 1; sink += p->a; } } return sink; }\n"),
    "mention_then_define_in_block": ("int sink;\nint main(void){ for (struct Ta *p = 0; sink < 3; sink++) "
                                     "{ struct Ta *(*f)(struct Tc *); struct Ta { int a; } x; "
                                     "{ struct Ta y; y.a = 1; sink += y.a; } } return sink; }\n"),
    "shadow_in_sibling_blocks": ("struct T;\nint main(void){ int r = 0; { struct T { int a; } t; t.a = 1; "
                                 "r += t.a; { struct T *p = &t; r += p->a; } } "
                                 "{ struct T *q = 0; r += !q; } return r; }\n"),
    "anonymous_typedef_in_block": ("int main(void){ unsigned r = 0; { typedef struct { char a[3]; } An; "
                                   "An v; r += sizeof(v); } return (int)r; }\n"),
    "anonymous_in_anonymous": ("int main(void){ unsigned r = 0; { typedef struct { struct { int x; "
                               "union { char c; int i; } u; } in; char t; } Out; Out o; Out *p = &o; "
                               "o.in.x = 1; r += p->in.x + sizeof(o); } return (int)r; }\n"),
    "two_anonymous_typedefs": ("int main(void){ unsigned r = 0; { typedef struct { char a; } A; "
                               "typedef struct { char a; } B; A x; B y; A *p = &x; B *q = &y; "
                               "r += p == 0; r += q == 0; } return (int)r; }\n"),
    "definition_in_sizeof": ("int main(void){ unsigned r = 0; { r += sizeof(struct TB { char a[2]; }); "
                             "struct TB *p = 0; r += p == 0; } return (int)r; }\n"),
    "definition_in_sizeof_typedef": ("int main(void){ unsigned r = 0; { r += sizeof(struct TB { char a[2]; }); "
                                     "typedef struct TB Tq; Tq *tp = 0; r += tp == 0; } return (int)r; }\n"),
    "definition_in_if_condition": ("int main(void){ unsigned r = 0; { if (sizeof(struct TB { char a[2]; }) == 2) "
                                   "r++; struct TB *p = 0; r += p == 0; } return (int)r; }\n"),
    "definition_in_while_condition": ("int main(void){ unsigned r = 0; { while (sizeof(struct TW { char a[2]; }) < 2) "
                                      "r++; struct TW *p = 0; r += p == 0; } return (int)r; }\n"),
}

# A function-pointer array takes its own length, so it must not inherit the
# dimensions of the declarator before it.
FUNCPTR_ARRAY_SHAPES = {
    "after_1d": ("static int cb(int x){return x+1;} int main(void){ int r=0; "
                 "{ int a[4]; int (*fa[2])(int)={cb,cb}; a[0]=1; r=fa[1](1)+a[0]; } return r; }\n"),
    "nested_after_1d": ("int cb(int x){return x;} int main(void){ int a[4]; "
                        "{ int b[3]; int (*fb[2])(int); fb[0]=cb; fb[1]=cb; "
                        "a[0]=fb[1](1)+b[0]; return a[0]; } }\n"),
    "after_2d": ("int cb(int x){return x;} int main(void){ { int m[2][3]; int (*f[5])(int); "
                 "f[0]=cb; m[0][0]=f[0](1); return m[0][0] + (int)sizeof f; } }\n"),
    "after_3d": ("int cb(int x){return x;} int main(void){ { int m[2][3][4]; int (*f[6])(int); "
                 "f[0]=cb; m[0][0][0]=f[0](1); return m[0][0][0] + (int)sizeof f; } }\n"),
    "first": ("int cb(int x){return x;} int main(void){ { int (*f[3])(int); f[2]=cb; "
              "return f[2](1); } }\n"),
    "static": ("int cb(int x){return x;} int main(void){ { int a[7]; static int (*f[2])(int); "
               "f[0]=cb; a[0]=f[0](1); return a[0]; } }\n"),
}


def compile_source(source, audit, flags=()):
    env = {k: v for k, v in os.environ.items()
           if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS")}
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
        env["DCC_BIND_STATS"] = "1"
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        path = Path(work) / "t.c"
        path.write_text(source)
        done = subprocess.run(
            [str(DCC), str(path), "-o", str(Path(work) / "t.mac"), *flags],
            env=env, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, check=False)
        out = Path(work) / "t.mac"
        done.mac = out.read_text(errors="replace") if out.exists() else ""
        done.work = work
        return done


def audited_decls(stderr):
    return sum(int(v) for v in re.findall(r"S2c1\.audit_decls=(\d+)", stderr))


class BindAuditTests(unittest.TestCase):
    def check(self, source, minimum, flags=()):
        plain = compile_source(source, False, flags)
        audited = compile_source(source, True, flags)
        self.assertEqual(audited.returncode, plain.returncode, audited.stderr)
        self.assertNotIn("bind audit", audited.stderr)
        self.assertEqual(audited.mac.replace(audited.work, "W"),
                         plain.mac.replace(plain.work, "W"))
        self.assertGreaterEqual(audited_decls(audited.stderr), minimum)

    def test_tags_first_named_in_a_block(self):
        for name, source in TAG_SHAPES.items():
            with self.subTest(name):
                self.check(source, 1)

    def test_tags_named_again_after_first_mention(self):
        for name, source in TAG_REMENTION_SHAPES.items():
            with self.subTest(name):
                plain = compile_source(source, False)
                self.assertEqual(plain.returncode, 0, plain.stderr)
                self.check(source, 1)

    def test_funcptr_array_geometry(self):
        for name, source in FUNCPTR_ARRAY_SHAPES.items():
            with self.subTest(name):
                self.check(source, 1)

    def test_funcptr_array_debug_dims_are_its_own(self):
        source = ("int cb(int x){return x;} int main(void){ { int a[7]; "
                  "int (*fa[2])(int); fa[0]=cb; return fa[0](a[0]); } }\n")
        done = compile_source(source, False, ("-g",))
        row = [l for l in done.mac.splitlines() if l.startswith(';@dcc-var "_main" "fa"')]
        self.assertEqual(len(row), 1, done.mac)
        self.assertTrue(row[0].endswith(' "2"'), row[0])
        self.check(source, 1, ("-g",))

    def test_shadowing_statics_const_and_register(self):
        self.check(SHADOW, 10)

    def test_variable_length_array(self):
        self.check(VLA, 1)

    def test_repeated_inline_calls_and_for_init(self):
        self.check(INLINE_CALLS, 5)

    def test_extern_and_function_declarators(self):
        self.check(EXTERN_AND_FUNCTION, 3)

    def test_dead_statement_with_reentry_label(self):
        self.check(REENTRY_LABEL, 1)

    def test_inline_body_expansion(self):
        self.check(INLINE_BODY, 1)

    def test_narrowing_probe_leaves_frame_alone(self):
        self.check(PROBE_FRAME, 2)

    def test_switch_declaration_probe_leaves_labels_alone(self):
        source = ("int f(int n, int x)\n{\n    switch (x) {\n    case 1:\n"
                  "        ;\n        int a[n];\n        a[0] = 1;\n        break;\n"
                  "    default:\n        break;\n    }\n    return 0;\n}\n")
        plain = compile_source(source, False)
        audited = compile_source(source, True)
        stats = lambda text: re.sub(r"\S*/t\.c", "t.c", "".join(
            line + "\n" for line in text.splitlines()
            if not line.startswith("; BIND-STATS")))
        self.assertEqual(stats(audited.stderr), stats(plain.stderr))
        self.assertNotIn("DCC-E0708", audited.stderr)

    def test_audit_is_off_by_default(self):
        done = compile_source(SHADOW, False)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("S2c1.", done.stderr)

    def test_block_scope_fixtures(self):
        for name in ("tblkshd.c", "tblkhide.c", "tblkbind.c", "tblkstor.c"):
            path = ROOT / "tests" / name
            if path.exists():
                self.check(path.read_text(), 1)


if __name__ == "__main__":
    unittest.main()
