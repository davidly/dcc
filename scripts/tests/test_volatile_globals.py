"""Which globals dcc names to dccpeep as volatile; build dcc before running."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = """struct plain { int a; };
struct leaf { int a; volatile int b; };
union both { int a; struct { struct leaf l[2]; } s; };
struct points { struct leaf *p; volatile int *q; int *volatile *r; };
struct own { int *volatile p; };
volatile int whole;
struct plain p1;
struct leaf l1, l2[3];
extern union both u1;
struct points q1, *q2;
struct own o1;
struct leaf f1(void);
int main(void) { static struct leaf s1; s1.b = u1.a; return s1.b + p1.a; }
"""


@unittest.skipUnless((ROOT / "dcc").is_file(), "built dcc required")
class VolatileGlobalTests(unittest.TestCase):
    def test_members_make_a_global_volatile(self):
        with tempfile.TemporaryDirectory(prefix="dcc-volatile-") as directory:
            path = Path(directory)
            (path / "vg.c").write_text(SOURCE)
            subprocess.run([str(ROOT / "dcc"), str(path / "vg.c"), "-o", str(path / "vg.mac")],
                           cwd=ROOT, check=True, capture_output=True, timeout=30)
            names = re.findall(r"^;@dcc\.volatile-global (\w+)$",
                               (path / "vg.mac").read_text(), re.M)
        local = [name for name in names if name.startswith("_Z")]
        self.assertEqual(len(local), 1)
        self.assertEqual(sorted(set(names) - set(local)),
                         ["_l1", "_l2", "_o1", "_u1", "_whole"])


if __name__ == "__main__":
    unittest.main()
