"""Regression tests: dcc must fail when writing final assembly output fails.

Covers both output forms (``-o <file>`` and ``-o -`` on stdout) against a
device that discards and errors on every write (``/dev/full``), plus a
successful control for each form.  Host-side only: no target run involved.
"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DCC = REPO_ROOT / ("dcc.exe" if os.name == "nt" else "dcc")

SOURCE = "int main(void) { return 0; }\n"

DEV_FULL = "/dev/full"
HAS_DEV_FULL = os.path.exists(DEV_FULL)


@unittest.skipUnless(DCC.is_file(), "built DCC tools are required")
class DccOutputWriteFailureTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix="dcc-outwrite-")
        self.addCleanup(self._tmp.cleanup)
        self.source = Path(self._tmp.name) / "small.c"
        self.source.write_text(SOURCE, encoding="ascii")

    def run_dcc(self, args, stdout=subprocess.PIPE):
        return subprocess.run(
            [str(DCC), "-I", str(REPO_ROOT)] + args,
            cwd=self._tmp.name,
            stdout=stdout,
            stderr=subprocess.PIPE,
            text=True,
        )

    @unittest.skipUnless(HAS_DEV_FULL, "/dev/full is not available")
    def test_file_output_write_failure_is_reported(self):
        result = self.run_dcc(
            [str(self.source), "-o", DEV_FULL],
            stdout=subprocess.DEVNULL,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cannot write output", result.stderr)

    @unittest.skipUnless(HAS_DEV_FULL, "/dev/full is not available")
    def test_stdout_output_write_failure_is_reported(self):
        with open(DEV_FULL, "wb") as dev_full:
            result = self.run_dcc([str(self.source), "-o", "-"], stdout=dev_full)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cannot write output", result.stderr)

    @unittest.skipUnless(
        sys.platform.startswith("linux") and HAS_DEV_FULL and shutil.which("cc")
        and (REPO_ROOT / "build" / "dcc" / "dcc.o").is_file(),
        "Linux, /dev/full, cc, and the default dcc build objects are required",
    )
    def test_earlier_unbuffered_write_failure_is_reported(self):
        work = Path(self._tmp.name)
        wrapper = work / "wrapper.c"
        wrapper.write_text(
            '#include <stdio.h>\n'
            '#include <string.h>\n'
            'int __real_main(int, char **);\n'
            'FILE *__real_fopen(const char *, const char *);\n'
            'int __wrap_main(int argc, char **argv) {\n'
            '    setvbuf(stdout, NULL, _IONBF, 0);\n'
            '    return __real_main(argc, argv);\n'
            '}\n'
            'FILE *__wrap_fopen(const char *path, const char *mode) {\n'
            '    FILE *f = __real_fopen(path, mode);\n'
            '    if (f && strcmp(path, "/dev/full") == 0)\n'
            '        setvbuf(f, NULL, _IONBF, 0);\n'
            '    return f;\n'
            '}\n',
            encoding="ascii",
        )
        compiler = work / "dcc-unbuffered"
        # Match build-dcc.py so objects from removed or renamed sources stay out.
        sources = sorted((REPO_ROOT / "src" / "dcc").glob("*.c"))
        objects = [REPO_ROOT / "build" / "dcc" / (src.stem + ".o") for src in sources]
        subprocess.run(
            ["cc", str(wrapper)] + [str(obj) for obj in objects]
            + ["-Wl,--wrap=main", "-Wl,--wrap=fopen", "-o", str(compiler)],
            check=True, capture_output=True, text=True, timeout=60,
        )
        self.source.write_text("", encoding="ascii")
        for output in (DEV_FULL, "-"):
            with self.subTest(output=output), open(DEV_FULL, "wb") as dev_full:
                result = subprocess.run(
                    [str(compiler), "-c", str(self.source), "-o", output],
                    stdout=dev_full, stderr=subprocess.PIPE, text=True, timeout=30,
                )
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("cannot write output", result.stderr)

    def test_file_output_success_control(self):
        output = Path(self._tmp.name) / "SMALL.mac"
        result = self.run_dcc(
            [str(self.source), "-o", str(output)],
            stdout=subprocess.DEVNULL,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("built with dcc", output.read_text(encoding="ascii"))

    def test_stdout_output_success_control(self):
        result = self.run_dcc([str(self.source), "-o", "-"])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("built with dcc", result.stdout)


if __name__ == "__main__":
    unittest.main()
