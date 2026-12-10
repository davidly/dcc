from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
DCC = ROOT / "dcc"
TESTS = ROOT / "tests"

# The only name-keyed barriers the identity binding keeps for a declaration of
# the bind arena that carries no id; a new class must be classified on purpose.
KNOWN_BARRIERS = {"extern", "funcptr", "rowptr", "array", "tagblock", "unscanned_enum",
                  "static_assert", "enum_shadow", "invalid_redecl", "incomplete_scan1"}

SHAPES = {
    "extern_in_block": "int g; int main(void){ int r=1; { int g=2; { extern int g; r+=g; } r+=g; } return r; }\n",
    "funcptr_in_block": "int cb(int x){return x;} int main(void){ { int (*f)(int)=cb; int a=f(1); { int a2=a; return a2; } } }\n",
    "array_in_block": "int main(void){ int a[3]; { int a[2]; a[0]=1; { int b=a[0]; return b; } } return a[0]; }\n",
    "tag_in_block": "int main(void){ { struct S {int a;} s; s.a=2; { struct S t; t.a=3; return s.a+t.a; } } }\n",
    "enum_in_expression": "int main(void){ int n=(int)sizeof(enum {A,B}); { int A2=n; return A2+B; } }\n",
    "typedef_in_block": "typedef int T; int main(void){ T x=1; { typedef long T; T y=2; return (int)y+x; } }\n",
    "for_init": "int main(void){ int i=9, r=0; for (int i=0;i<3;i++) { int i2=i; r+=i2; } return r+i; }\n",
    "kr_function": "int f(a,b) int a; int b; { { int a=b; return a; } } int main(void){ return f(1,2); }\n",
    "goto_over_decl": "int main(void){ int r=0; goto L; { int x=1; r+=x; } L: { int x=2; r+=x; } return r; }\n",
    "dead_span": "int main(void){ int r=0; if (0) { int x=1; r+=x; } else r=2; return r; }\n",
    "static_assert_in_block": "int main(void){ { int t=2; _Static_assert(sizeof(int)==2,\"i\"); { int u=t; return u; } } }\n",
    "enum_shadows_global": "int a=1000; int main(void){ { enum { a=36 }; int c=a+1; return c; } }\n",
    "enum_shadows_local": "int main(void){ int a=1000; { enum { a=36 }; int c=a+1; return c; } }\n",
    "redeclaration": "int main(void){ int x=1; int x=2; return x; }\n",
    "enum_for_while": "int main(void){ int n=2,r=0; while(n--){ enum{a=3}; for(int a=0;a<2;a++) r+=a; int d=4; r+=d; } return r; }\n",
    "enum_for_switch": "int main(void){ int r=0; switch(1){ case 1: { enum{a=3}; for(int a=0;a<2;a++) r+=a; int d=4; r+=d; } } return r; }\n",
    "enum_for_label": "int main(void){ int r=0; L: { enum{a=3}; for(int a=0;a<2;a++) r+=a; int d=4; r+=d; } if(r<0) goto L; return r; }\n",
    "enum_for_else": "int main(void){ int r=0; if(r) r=1; else { enum{a=3}; for(int a=0;a<2;a++) r+=a; int d=4; r+=d; } return r; }\n",
    "enum_for_types": "int gx; int main(void){ long r=0; { enum{a=3}; for(long a=0;a<2;a++){ struct {int p;} s1; typedef int TI; extern int gx; static int st=5; struct N {char c;} nm; TI t=2; s1.p=1; nm.c=1; r+=a+s1.p+t+st+gx+nm.c; } struct {long z;} s2; typedef long TL; TL u=4; s2.z=u; r+=s2.z; } { struct {int w;} s3; s3.w=7; r+=s3.w; } return (int)r; }\n",
    "clm_static_first": "int f(int n){ int acc=0; { static int x[3]={1,2,3}; enum{a=1}; for(long a=0;a<n;a++){ acc+=x[a]; } } return acc; }\nint main(void){ return f(2); }\n",
    "clm_enum_first": "int f(int n){ int acc=0; { enum{a=1}; static int x[3]={1,2,3}; for(long a=0;a<n;a++){ acc+=x[a]; } } return acc; }\nint main(void){ return f(2); }\n",
    "clm_clit": "int f(int n){ int acc=0; { static int *p=(int[]){1,2,3}; static int q[2]={5,6}; enum{a=1}; for(long a=0;a<n;a++){ acc+=p[a]+q[a]; } } return acc; }\nint main(void){ return f(2); }\n",
}


def compile_source(path, verify, extra=(), flags=()):
    env = {k: v for k, v in os.environ.items() if k != "DCC_S3P1_VERIFY"}
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        out = Path(work) / "t.mac"
        counters = Path(work) / "t.cnt"
        if verify:
            env["DCC_S3P1_VERIFY"] = str(counters)
        done = subprocess.run(
            [str(DCC), str(path), "-o", str(out), *flags],
            env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
        done.mac = out.read_text(errors="replace") if out.exists() else ""
        done.counters = counters.read_text() if counters.exists() else ""
        return done


def counter_map(text):
    return {k: int(v) for k, v in
            (line.split("=", 1) for line in text.splitlines() if "=" in line)}


class ScanPositionRecordTests(unittest.TestCase):
    def test_fixture_counters_match_the_golden_file(self):
        done = compile_source(TESTS / "ts3p1.c", True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(done.stderr, "")
        self.assertEqual(done.counters, (TESTS / "baselines" / "ts3p1.cnt").read_text())

    def test_fixture_has_no_failing_class(self):
        done = compile_source(TESTS / "ts3p1.c", True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual([k for k in counter_map(done.counters)
                          if ".BAD." in k and not k.startswith("use.bind0.")], [])

    def test_fixture_output_matches_the_host_compiler(self):
        clang = shutil.which("clang") or shutil.which("gcc")
        if clang is None:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            exe = Path(work) / "t"
            subprocess.run([clang, "-std=gnu99", "-w", str(TESTS / "ts3p1.c"), "-o", str(exe)],
                           check=True)
            done = subprocess.run([str(exe)], text=True, stdout=subprocess.PIPE, check=True)
        self.assertEqual(done.stdout, (TESTS / "baselines" / "ts3p1.txt").read_text())

    def test_shapes_verify_clean_and_only_known_barriers(self):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            for name, source in SHAPES.items():
                path = Path(work) / (name[:8] + ".c")
                path.write_text(source)
                with self.subTest(name):
                    done = compile_source(path, True)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertEqual(done.stderr, "")
                    counters = counter_map(done.counters)
                    self.assertEqual([k for k in counters if k.startswith("FAIL.")], [])
                    self.assertFalse(any(k.startswith("incomplete.") for k in counters))
                    for key in counters:
                        if key.startswith("use.barrier."):
                            self.assertIn(key.split(".", 2)[2], KNOWN_BARRIERS)

    def test_a_statement_the_ast_build_declines_marks_the_function_incomplete(self):
        source = "int main(void){ int r=0; { r = 1 +; } { int x=2; r+=x; } return r; }\n"
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            path = Path(work) / "inc.c"
            path.write_text(source)
            plain = compile_source(path, False)
            checked = compile_source(path, True)
        self.assertNotEqual(plain.returncode, 0)
        self.assertEqual(checked.returncode, plain.returncode)
        self.assertEqual(checked.stderr, plain.stderr)
        self.assertIn("incomplete.build", counter_map(checked.counters))

    def test_invalid_for_init_storage_leaves_the_output_unchanged(self):
        source = ("int g;\nint main(void){ int r=0;\n"
                  "  for (static int s = 0; s < 1; s++) { int a = 1; r += a; }\n"
                  "  for (extern int g; g < 1; g++) ;\n"
                  "  for (typedef int T; 0; ) ;\n"
                  "  { int d = 4; r += d; }\n  return r; }\n")
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            path = Path(work) / "inv.c"
            path.write_text(source)
            plain = compile_source(path, False)
            checked = compile_source(path, True)
        self.assertNotEqual(plain.returncode, 0)
        self.assertEqual(checked.returncode, plain.returncode)
        self.assertEqual(checked.stderr, plain.stderr)
        self.assertEqual(checked.mac.splitlines()[1:], plain.mac.splitlines()[1:])
        self.assertNotIn("_Z0", plain.mac)

    def test_output_is_independent_of_the_verify(self):
        for flags in ((), ("-g",), ("-gline",)):
            with self.subTest(flags=flags):
                plain = compile_source(TESTS / "ts3p1.c", False, flags=flags)
                checked = compile_source(TESTS / "ts3p1.c", True, flags=flags)
                self.assertEqual(checked.returncode, plain.returncode)
                self.assertEqual(checked.stderr, plain.stderr)
                self.assertEqual(checked.mac, plain.mac)


REPLAYED_ANON = (
    "int f(int n)\n{\n    int acc = 0;\n    {\n        enum { a = 1 };\n"
    "        for (long a = 0; a < n; a++) { struct { char w; } an8; acc += (int)sizeof(an8); }\n"
    "    }\n%s    return acc;\n}\n\n"
    "struct { int p; int q; } gx;\n\n"
    "int main(void)\n{\n    gx.p = f(2);\n    return gx.p;\n}\n")

TWO_FUNCTIONS_WITH_STATICS = (
    "static int one(int n)\n{\n    enum { a = 1 };\n    int acc = 0;\n"
    "    for (long a = 0; a < n; a++) {\n        static int st1 = 7;\n        acc += st1;\n    }\n"
    "    return acc;\n}\n\n"
    "static int two(int )\n{\n    enum { a = 1 };\n    int acc = 0;\n"
    "    for (long a = 0; a < n; a++) {\n        static int st2 = 3;\n        acc += st2;\n    }\n"
    "    return acc;\n}\n\n"
    "int main(void)\n{\n    return one(1);\n}\n")


class RowOverflowTests(unittest.TestCase):
    """An identifier keeps its row in a short: a function with more rows than
    that holds is incomplete, so every reader keeps the name answer."""

    @staticmethod
    def source(blocks):
        typedefs = ", ".join("T%d" % k for k in range(100))
        return ("int main(int n)\n{\n    int s = n, i;\n    for (i = 0; i < n; i++)\n"
                "        s += sizeof(s) + i;\n" +
                "    { typedef int %s; }\n" % typedefs * blocks +
                "    return s;\n}\n")

    def compile_blocks(self, blocks, verify):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            path = Path(work) / "rows.c"
            path.write_text(self.source(blocks))
            return compile_source(path, verify)

    def test_a_function_with_too_many_rows_is_incomplete_and_unchanged(self):
        plain = self.compile_blocks(330, False)
        checked = self.compile_blocks(330, True)
        self.assertEqual(plain.returncode, 0, plain.stderr)
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertEqual(checked.mac, plain.mac)
        counters = counter_map(checked.counters)
        self.assertEqual(counters.get("incomplete.rows"), 1)
        self.assertFalse([k for k in counters if k.startswith("FAIL")])

    def test_a_function_just_below_the_limit_is_complete(self):
        checked = self.compile_blocks(326, True)
        self.assertEqual(checked.returncode, 0, checked.stderr)
        counters = counter_map(checked.counters)
        self.assertNotIn("incomplete.rows", counters)
        self.assertFalse([k for k in counters if k.startswith("FAIL")])


class RecordOnlyWalkLeavesNoTraceTests(unittest.TestCase):
    """The expected values were taken from the compiler before the record-only
    walk existed (dfc5696d): the walk must not change what is emitted."""

    def compile_text(self, name, source, flags=()):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            path = Path(work) / name
            path.write_text(source)
            return compile_source(path, False, flags=flags)

    def test_anonymous_struct_in_a_rejected_statement_keeps_its_debug_number(self):
        for flags in (("-g",), ("-gline",)):
            with self.subTest(flags=flags):
                done = self.compile_text("anon.c", REPLAYED_ANON % "", flags)
                self.assertEqual(done.returncode, 0, done.stderr)
                records = [line for line in done.mac.splitlines() if ";@dcc-struct" in line]
                self.assertEqual(records, [';@dcc-struct 1 1 0 "__anon_1"'])

    def test_diagnostic_names_the_anonymous_struct_the_parent_numbered(self):
        done = self.compile_text("anondiag.c", REPLAYED_ANON % "    { struct  long z; } an9;\n")
        self.assertEqual(done.returncode, 1)
        self.assertIn("variable 'z' has incomplete type 'struct __anon_10'", done.stderr)
        self.assertNotIn("__anon_11", done.stderr)
        self.assertEqual(done.stderr.count("error DCC-"), 8)

    def test_failed_compile_does_not_emit_the_statics_of_a_rejected_statement(self):
        done = self.compile_text("statics.c", TWO_FUNCTIONS_WITH_STATICS)
        self.assertEqual(done.returncode, 1)
        self.assertIn("\tdw 7\n", done.mac)
        self.assertNotIn("\tdw 3\n", done.mac)


REJECTED_WITH_STATIC = (
    "extern int puts(const char *);\n"
    "static int sg = 4;\n"
    "int f(int n)\n{\n    int acc = 0;\n    puts(\"first-string\");\n    sg = n;\n"
    "    {\n        enum { a = 1 };\n"
    "        for (long a = 0; a < n; a++) {\n%s"
    "            acc += (int)a;\n        }\n    }\n    return acc;\n}\n\n"
    "int main(void)\n{\n    return f(2);\n}\n")


class RecordOnlyWalkRestoresTheTablesTests(unittest.TestCase):
    """Expected fragments taken from dfc5696d: a string, a mangled name or a
    global the walk adds or rewrites must not outlive it."""

    compile_text = RecordOnlyWalkLeavesNoTraceTests.compile_text

    def test_string_of_a_rejected_static_keeps_the_pool_order(self):
        done = self.compile_text("pool.c", REJECTED_WITH_STATIC %
                                 "            static const char *sp = \"static-pool-string\";\n"
                                 "            acc += sp[0];\n", ())
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("\tld hl,S0\n", done.mac)
        self.assertIn("S0:\n\tdb 102,105,114,115,116,45,115,116,114,105,110,103,0\nS1:\n",
                      done.mac)

    def test_mangled_names_do_not_shift_after_a_rejected_static(self):
        done = self.compile_text("mangle.c", REJECTED_WITH_STATIC %
                                 "            static int *pi = &sg;\n"
                                 "            acc += *pi;\n", ())
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("\tld (_Z0002),hl\n", done.mac)
        self.assertNotIn("_Z0001", done.mac)
        self.assertIn("_Z0002:\n\tdw 4\n", done.mac)

    def test_a_static_the_replay_redeclares_keeps_its_initializer(self):
        # The replayed block statics reuse the backing names of the statics of
        # the same block, so the record-only walk rewrites initializers that
        # already hold data (expected data from the compiler before S3p1b).
        source = ("int f(int n)\n{\n    int acc = 0;\n    {\n"
                  "        static int *p = (int[]){1, 2, 3};\n"
                  "        static int *r = (int[]){40, 50, 60, 70};\n"
                  "        static int x[20] = {%s};\n"
                  "        enum { a = 1 };\n"
                  "        for (long a = 0; a < n; a++) { acc += p[a] + r[a] + x[19]; }\n"
                  "    }\n    return acc;\n}\n\nint main(void)\n{\n    return f(2);\n}\n"
                  % ", ".join(str(i) for i in range(1, 21)))
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            path = Path(work) / "claim.c"
            path.write_text(source)
            done = compile_source(path, True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertGreaterEqual(counter_map(done.counters).get("scan1.replayed_rejected", 0), 1)
        self.assertIn("_Z0004:\n" + "".join("\tdw %d\n" % i for i in range(1, 21)), done.mac)
        self.assertIn("_Z0007:\n\tdb 1\n\tdb 0\n\tdb 2\n\tdb 0\n\tdb 3\n\tdb 0\n", done.mac)
        self.assertIn("_Z0009:\n\tdb 40\n\tdb 0\n\tdb 50\n\tdb 0\n\tdb 60\n\tdb 0\n\tdb 70\n\tdb 0\n",
                      done.mac)


if __name__ == "__main__":
    unittest.main()
