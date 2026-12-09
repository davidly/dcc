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
KNOWN_BARRIERS = {"extern", "funcptr", "rowptr", "array", "tagblock", "unscanned_enum"}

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
        golden = (TESTS / "baselines" / "ts3p1.cnt").read_text()
        self.assertEqual(done.counters.split("--")[0].strip(), golden.strip())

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
                    for key in counters:
                        if key.startswith("use.barrier."):
                            self.assertIn(key.split(".", 2)[2], KNOWN_BARRIERS)

    def test_output_is_independent_of_the_verify(self):
        for flags in ((), ("-g",), ("-gline",)):
            with self.subTest(flags=flags):
                plain = compile_source(TESTS / "ts3p1.c", False, flags=flags)
                checked = compile_source(TESTS / "ts3p1.c", True, flags=flags)
                self.assertEqual(checked.returncode, plain.returncode)
                self.assertEqual(checked.stderr, plain.stderr)
                self.assertEqual(checked.mac, plain.mac)


if __name__ == "__main__":
    unittest.main()
