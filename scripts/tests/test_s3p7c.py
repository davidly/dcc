from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
DCC = ROOT / "dcc"

# `@x@` is a use of x: written `(*&x)` in the starred program and `x` in the plain one.
# C11 6.5.3.2p3 makes the two the same, so the AST builder must hand the same tree
# to MIR and the output must be identical.
SHAPES = {
    "compare_u32": "int f(void){ unsigned long b = (long)-41; if (1 > @b@) return 1; return 0; }\n",
    "read_char": "int f(void){ signed char c = -3; return @c@ + 1; }\n",
    "read_long_sum": "long f(void){ long a = 100000L; long b = 7; return @a@ + @b@; }\n",
    "write_short": "int f(void){ short s = 1; @s@ = 9; return s; }\n",
    "incdec_unsigned": "unsigned f(void){ unsigned u = 65535u; @u@++; ++@u@; return u; }\n",
    "compound_byte": "int f(void){ unsigned char b = 250; @b@ += 10; @b@ <<= 1; return b; }\n",
    "member_via_pointer": "struct S { int a; int b; };\nint f(struct S *s){ @s@->b = 3; return @s@->a + s->b; }\n",
    "parameters": "int f(int a, char b){ @a@ += @b@; return @a@; }\n",
    "global": "long g = 5;\nlong f(void){ @g@ += 2; return @g@; }\n",
    "static_local": "int f(void){ static int n; @n@++; return n; }\n",
    "for_init": "int f(void){ int s = 0; for (int i = 0; @i@ < 4; @i@++) s += @i@; return s; }\n",
    "nested_block": "int f(void){ int s = 0; { int t = 3; { int u = t + 1; @u@ += 2; s += @u@; } } return s; }\n",
    "volatile_object": "int f(void){ volatile int v = 5; @v@ = 8; return @v@; }\n",
    "float_object": "int f(void){ float x = 1.5f; @x@ = @x@ * 2.0f; return (int)@x@; }\n",
    "sizeof_operand": "int f(void){ long l; return (int)sizeof(@l@); }\n",
    "address_taken_elsewhere": "int f(void){ int x = 1; int *p = &x; @x@ = 7; return *p + x; }\n",
    "address_of_the_pair": "int f(void){ int x = 1; int *p = &@x@; return *p; }\n",
}

# Objects the fold leaves alone, or whose code is not yet the plain code (the lexer
# pre-scan still marks a pointer object address-taken): they must still compile.
UNFOLDED = {
    "pointer_index": "int f(int *p){ int k = *(*&p); return k + (*&p)[1]; }\n",
    "pointer_store": "int f(int *p){ *(*&p) = 4; return *(*&p); }\n",
    "array_index": "int f(void){ int a[3]; a[1] = 4; return (*&a)[1]; }\n",
    "array_sizeof": "int f(void){ int a[3]; return (int)sizeof(*&a); }\n",
    "struct_member": "struct S { int a; };\nint f(void){ struct S s; s.a = 2; return (*&s).a; }\n",
    "function_pointer": "int h(int v){ return v; }\nint f(void){ int (*fp)(int) = h; return fp(2); }\n",
}

FLAGS = ((), ("-g",), ("-fno-narrow",))


def compile_source(text, flags=()):
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        # The same relative name for every program, so -g output is comparable.
        (Path(work) / "t.c").write_text(text)
        out = Path(work) / "t.mac"
        done = subprocess.run([str(DCC), "-I", str(ROOT), "t.c", "-o", "t.mac", *flags], cwd=work, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
        done.mac = out.read_text(errors="replace") if out.exists() else ""
        return done


def render(template, starred):
    parts = template.split("@")
    # parts alternate text, name, text, name, ...
    return "".join(part if n % 2 == 0 else ("(*&%s)" % part if starred else part)
                   for n, part in enumerate(parts))


class DerefOfAddressTests(unittest.TestCase):
    def test_starred_use_compiles_to_the_plain_use(self):
        for name, template in SHAPES.items():
            for flags in FLAGS:
                with self.subTest(name, flags=flags):
                    plain = compile_source(render(template, False), flags)
                    starred = compile_source(render(template, True), flags)
                    self.assertEqual(plain.returncode, 0, plain.stderr)
                    self.assertEqual(starred.returncode, 0, starred.stderr)
                    self.assertEqual(starred.stderr, plain.stderr)
                    self.assertEqual(starred.mac.splitlines()[1:], plain.mac.splitlines()[1:])

    def test_unfolded_objects_still_compile(self):
        for name, source in UNFOLDED.items():
            with self.subTest(name):
                done = compile_source(source)
                self.assertEqual(done.returncode, 0, done.stderr)

    def test_a_register_object_still_may_not_have_its_address_taken(self):
        for name, source in (("read", "int f(void){ register int r = 1; return *&r; }\n"),
                             ("address_of_pair", "int f(void){ register int r = 1; int *p = &*&r; return p != 0; }\n")):
            with self.subTest(name):
                done = compile_source(source)
                self.assertEqual(done.returncode, 1)
                self.assertIn("cannot take address of register object", done.stderr)

    def test_va_start_still_needs_a_bare_identifier(self):
        template = ("#include <stdarg.h>\nint f(int n, ...){ va_list ap; int r; va_start(ap, %s); "
                    "r = va_arg(ap, int); va_end(ap); return r; }\n")
        for spelling in ("*&n", "(*&n)"):
            with self.subTest(spelling):
                done = compile_source(template % spelling, ())
                self.assertEqual(done.returncode, 1)
                self.assertIn("va_start needs the last named parameter", done.stderr)
        accepted = compile_source(template % "(n)", ())
        self.assertEqual(accepted.returncode, 0, accepted.stderr)

    def test_invalid_operands_keep_their_diagnostics(self):
        cases = {
            "rvalue_literal": ("int f(void){ return *&5; }\n", "cannot take address of an rvalue"),
            "rvalue_expression": ("int f(int a, int b){ return *&(a + b); }\n", "cannot take address of an rvalue"),
            "undeclared": ("int f(void){ return *&nothere; }\n", "use of undeclared identifier"),
        }
        for name, (source, message) in cases.items():
            with self.subTest(name):
                done = compile_source(source)
                self.assertEqual(done.returncode, 1)
                self.assertIn(message, done.stderr)


if __name__ == "__main__":
    unittest.main()
