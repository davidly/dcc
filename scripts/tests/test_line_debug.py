import os
import subprocess
import tempfile
import unittest
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]
REQUIRED_TOOLS = [
    REPO_ROOT / "dcc",
    REPO_ROOT / "dccmake",
    REPO_ROOT / "dccpeep",
    REPO_ROOT / "dccrtlstrip",
    REPO_ROOT / "m80c",
    REPO_ROOT / "l80c",
]


@unittest.skipUnless(
    all(path.is_file() for path in REQUIRED_TOOLS),
    "built DCC tools are required",
)
class LineDebugTests(unittest.TestCase):
    def test_maximum_identifier_lto_markers_match(self):
        with tempfile.TemporaryDirectory(prefix="dcc-lto-name-") as directory:
            root = Path(directory)
            name = "f" * 63
            source = root / "longname.c"
            output = root / "LONGNAME.MAC"
            source.write_text(
                "int %s(void) { return 1; }\n"
                "int main(void) { return %s() != 1; }\n" % (name, name),
                encoding="ascii",
            )

            subprocess.run(
                [
                    str(REPO_ROOT / "dcc"),
                    "-I",
                    str(REPO_ROOT),
                    str(source),
                    "-o",
                    str(output),
                ],
                cwd=root,
                check=True,
                capture_output=True,
                text=True,
            )
            text = output.read_text(encoding="ascii")
            starts = [
                line for line in text.splitlines()
                if line.startswith(";@dcc.lto begin ")
            ]
            ends = [
                line for line in text.splitlines()
                if line.startswith(";@dcc.lto end ")
            ]
            self.assertEqual(
                [line[len(";@dcc.lto begin "):] for line in starts],
                [line[len(";@dcc.lto end "):] for line in ends],
            )

    def test_multimodule_line_debug_matches_release_code(self):
        with tempfile.TemporaryDirectory(prefix="dcc-line-debug-") as directory:
            root = Path(directory)
            (root / "main.c").write_text(
                "int helper(int value);\n"
                "int main(void)\n"
                "{\n"
                "    return helper(4) != 5;\n"
                "}\n",
                encoding="ascii",
            )
            (root / "module.c").write_text(
                "int helper(int value)\n"
                "{\n"
                "    return value + 1;\n"
                "}\n"
                "int unused_helper(int value)\n"
                "{\n"
                "    return value * 7;\n"
                "}\n",
                encoding="ascii",
            )
            (root / "dccmake.txt").write_text(
                "dcc-input=main.c,module.c\n"
                "dcc-output=LINEDEB\n"
                "dcc-debug=lines\n"
                f"dcc-runtime={REPO_ROOT / 'DCCRTL.MAC'}\n"
                f"dcc-include-directory={REPO_ROOT}\n"
                f"dcc-tool={REPO_ROOT / 'dcc'}\n"
                f"dccpeep-tool={REPO_ROOT / 'dccpeep'}\n"
                f"dccrtlstrip-tool={REPO_ROOT / 'dccrtlstrip'}\n"
                f"m80c-tool={REPO_ROOT / 'm80c'}\n"
                f"l80c-tool={REPO_ROOT / 'l80c'}\n"
                "dcc-use-emulated-m80=false\n"
                "dcc-use-emulated-l80=false\n",
                encoding="ascii",
            )

            # Native tool settings must win over unrelated installed tools.
            environment = dict(os.environ, M80C=str(root / "old-m80c"),
                               L80C=str(root / "old-l80c"))
            subprocess.run(
                [str(REPO_ROOT / "dccmake"), "dcc-debug=false"],
                cwd=root,
                env=environment,
                check=True,
                capture_output=True,
                text=True,
            )
            release = (root / "build" / "LINEDEB.COM").read_bytes()

            subprocess.run(
                [str(REPO_ROOT / "dccmake"), "-g"],
                cwd=root,
                env=environment,
                check=True,
                capture_output=True,
                text=True,
            )
            optimized = (root / "build" / "LINEDEB.COM").read_bytes()
            metadata = (root / "build" / "LINEDEB.DBG").read_text(
                encoding="ascii"
            )

            self.assertEqual(optimized, release)
            self.assertTrue(metadata.startswith("DCCDBG 2\n"))
            self.assertIn('"main.c"', metadata)
            self.assertIn('"module.c"', metadata)
            self.assertNotIn("unused_helper", metadata)
            self.assertEqual(
                metadata.count("function-begin "),
                metadata.count("function-end "),
            )
            self.assertGreater(metadata.count("function-begin "), 0)
            self.assertIn("\nvariable ", metadata)
            self.assertIn("\nlocation ", metadata)
            self.assertRegex(metadata, r"\nlocation [0-9A-F]{4} .* (?:frame|hl|de|bc|iy|const|out) -?[0-9]+\n")
    def test_scalar_metadata_ignores_later_pointer_to_array_declarator(self):
        sources = {
            "register": (
                "int f(void) { register int n; "
                "{ int (*pa)[4]; (void)pa; } n = 3; return n; }\n"
                "int main(void) { return f(); }\n"
            ),
            "plain": (
                "int f(void) { int n; int m; "
                "{ int (*pa)[4]; (void)pa; } n = 3; m = n; return m; }\n"
                "int main(void) { return f(); }\n"
            ),
        }
        with tempfile.TemporaryDirectory(prefix="dcc-var-meta-") as directory:
            root = Path(directory)
            for name, text in sources.items():
                source = root / (name + ".c")
                output = root / (name + ".mac")
                source.write_text(text, encoding="ascii")
                subprocess.run(
                    [str(REPO_ROOT / "dcc"), "-g", "-I", str(REPO_ROOT),
                     str(source), "-o", str(output)],
                    cwd=root, check=True, capture_output=True, text=True,
                )
                lines = output.read_text(encoding="ascii").splitlines()
                scalars = [
                    line for line in lines
                    if line.startswith(';@dcc-var "_f" "')
                    and line.split()[2] in ('"n"', '"m"')
                ]
                self.assertTrue(scalars, name)
                for line in scalars:
                    # type storage offset size is_array is_vla elem_size
                    # is_funcptr "dims": a scalar has neither geometry nor dims.
                    self.assertRegex(line, r' 0 0 0 0 ""$', (name, line))

    def test_initialized_arrays_keep_their_variable_records(self):
        # One copy loop covers the declarations at the start of main.
        source = REPO_ROOT / "tests" / "tnegidx.c"
        with tempfile.TemporaryDirectory(prefix="dcc-var-ends-") as directory:
            output = Path(directory) / "TNEGIDX.MAC"
            subprocess.run(
                [str(REPO_ROOT / "dcc"), "-gline", "-I", str(REPO_ROOT),
                 "-I", str(REPO_ROOT / "tests"), str(source),
                 "-o", str(output)],
                check=True, capture_output=True, text=True,
            )
            records = [
                line.split() for line
                in output.read_text(encoding="ascii").splitlines()
                if line.startswith(";@dcc-var")
            ]
            # function, name, frame offset
            begun = [(r[1], r[2], r[5]) for r in records
                     if r[0] == ";@dcc-var" and r[1] == '"_main"']
            ended = [(r[1], r[2], r[3]) for r in records
                     if r[0] == ";@dcc-var-end"]
            self.assertEqual(len(begun), 7)
            self.assertEqual(sorted(begun), sorted(ended))

    def test_debug_builds_keep_the_length_of_rows(self):
        with tempfile.TemporaryDirectory() as directory:
            for option in ("-g", "-gline"):
                subprocess.run([str(REPO_ROOT / "dcc"), option, "-I", str(REPO_ROOT),
                                str(REPO_ROOT / "tests" / "trowlen.c"), "-o",
                                str(Path(directory) / "trowlen.mac")],
                               cwd=REPO_ROOT, check=True, capture_output=True, text=True)


if __name__ == "__main__":
    unittest.main()
