"""A byte against a byte constant is one cp, whatever the constant's type; build dcc first."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NESTED = """#include <stdint.h>
int next(unsigned char c);
int take(char *out, const char *s)
{
    int n = 0;
    while (*s != 0) {
        char run[16];
        uint8_t length = 0;
        while (next((unsigned char)*s)) {
            if (length < %s)
                run[length++] = *s;
            ++s;
        }
        out[n++] = run[0];
    }
    return n;
}
"""
FUNCTION = """#include <stdint.h>
int hits;
int take(uint8_t v)
{
    char run[16];
    run[0] = 1;
    if (v < %s)
        ++hits;
    return hits + run[0];
}
"""
SIGNED = """int take(int x)
{
    while (x) {
        char run[16];
        run[0] = 1;
        if (x < %s)
            return run[0];
        --x;
    }
    return 0;
}
"""


@unittest.skipUnless((ROOT / "dcc").is_file() and (ROOT / "dccpeep").is_file(), "built dcc and dccpeep required")
class ByteCompareCodegenTests(unittest.TestCase):
    def compile(self, source, bound):
        with tempfile.TemporaryDirectory(prefix="dcc-byte-compare-") as directory:
            path = Path(directory)
            (path / "t.c").write_text(source % bound)
            for command in (["dcc", "-module", "-I" + str(ROOT), str(path / "t.c"), "-o", str(path / "t.mac")],
                            ["dccpeep", str(path / "t.mac"), str(path / "t.p.mac")]):
                subprocess.run([str(ROOT / command[0]), *command[1:]], cwd=ROOT, check=True,
                               capture_output=True, timeout=30)
            return (path / "t.p.mac").read_text()

    def test_byte_against_constant_is_one_cp(self):
        for source in (NESTED, FUNCTION):
            for bound, value in (("sizeof(run) - 1", 15), ("sizeof(run)", 16), ("15", 15), ("15u", 15)):
                with self.subTest(nested=source is NESTED, bound=bound):
                    code = self.compile(source, bound)
                    self.assertRegex(code, r"\tcp %d\b" % value)
                    self.assertNotIn("xor 128", code)
                    self.assertNotRegex(code, r"ld de,3278\d")

    def test_int_against_constant_keeps_all_bits(self):
        for bound in ("sizeof(run) - 1", "15"):
            with self.subTest(bound=bound):
                self.assertIsNone(re.search(r"ld a,\(ix\+4\)[^\n]*\n\tcp 15\n\tj[pr] n?c,", self.compile(SIGNED, bound)))


if __name__ == "__main__":
    unittest.main()
