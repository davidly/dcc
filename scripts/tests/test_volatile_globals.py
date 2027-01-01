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
# The objects are plain, the accesses are not.
ACCESSES = """typedef volatile int vint;
struct plain { int a; long l; };
int direct, inlined, array[4], local_pointer, param[2], assigned, untouched, other;
int stored[2], chained;
struct plain member;
static inline int rd(vint *p) { return *p; }
int f1(void) { return *(vint *)&direct & 1; }
int f2(void) { return rd(&inlined) + rd(&inlined); }
int f3(void) { return ((vint *)array)[2]; }
int f4(int c) { vint *p; other = 1; p = c ? &local_pointer : (vint *)&member.l; return *p; }
int f5(void) { static int kept; *(vint *)&kept = 1; return kept; }
static inline int ra(vint p[]) { return p[1]; }
int f7(void) { return ra(param) + ra(param); }
vint *vp;
int f8(void) { return *(vp = &assigned) & 1; }
struct holder { vint *p; vint *row[2]; } box;
int g1(struct holder *h) { return *(h->p = &stored[0]) + *(box.row[1] = &stored[1]); }
int g2(void) { vint *a, *b; return *(a = b = &chained) & 1; }
int *f6(void) { other = untouched; return &untouched; }
"""


@unittest.skipUnless((ROOT / "dcc").is_file(), "built dcc required")
class VolatileGlobalTests(unittest.TestCase):
    def names(self, source):
        with tempfile.TemporaryDirectory(prefix="dcc-volatile-") as directory:
            path = Path(directory)
            (path / "vg.c").write_text(source)
            subprocess.run([str(ROOT / "dcc"), str(path / "vg.c"), "-o", str(path / "vg.mac")],
                           cwd=ROOT, check=True, capture_output=True, timeout=30)
            names = re.findall(r"^;@dcc\.volatile-global (\w+)$",
                               (path / "vg.mac").read_text(), re.M)
        static_locals = [name for name in names if name.startswith("_Z")]
        self.assertEqual(len(static_locals), 1)
        return sorted(set(names) - set(static_locals))

    def test_members_make_a_global_volatile(self):
        self.assertEqual(self.names(SOURCE), ["_l1", "_l2", "_o1", "_u1", "_whole"])

    def test_accesses_through_pointers_to_volatile(self):
        self.assertEqual(self.names(ACCESSES),
                         ["_array", "_assigned", "_chained", "_direct", "_inlined", "_local_pointer", "_member",
                          "_param", "_stored"])

    @unittest.skipUnless((ROOT / "dccpeep").is_file(), "built dccpeep required")
    def test_dccpeep_keeps_an_unused_read(self):
        source = "volatile int v; int k, n; void f(void) { int a = v; a = k; n = a; }"
        with tempfile.TemporaryDirectory(prefix="dcc-volatile-") as directory:
            path = Path(directory)
            (path / "vr.c").write_text(source)
            subprocess.run([str(ROOT / "dcc"), str(path / "vr.c"), "-o", str(path / "vr.mac")],
                           cwd=ROOT, check=True, capture_output=True, timeout=30)
            subprocess.run([str(ROOT / "dccpeep"), str(path / "vr.mac"), str(path / "out.mac")],
                           cwd=ROOT, check=True, capture_output=True, timeout=30)
            self.assertIn("ld hl,(_v)", (path / "out.mac").read_text())


if __name__ == "__main__":
    unittest.main()
