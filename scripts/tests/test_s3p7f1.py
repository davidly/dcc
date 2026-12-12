"""Explicit width conversions folded into their consumers under exact path dominance, and a 16-bit widening folded into a long add; build dcc first."""
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
DCC = ROOT / "dcc"

# The tblkhide hides_struct_parameter shape at function scope: the typed lowering put
# the explicit widening of the byte between the constant and the add, the spilled
# selector's adjacency checks then stored the byte to a frame slot and reloaded it.
SLOT_ROUND_TRIP = """struct pair { int m; };

int hides_param(int n, struct pair p)
{
    unsigned char q = n;

    q += 4;
    return q;
}
"""

# Dropping the explicit widening of `t` makes the long add slower on its only path
# (402 against 282 nominal T-states), so the candidate is not dominant and the
# stream stays as the unfolded lowering emits it.
SLOWER_FOLD = """unsigned long add_wide(unsigned a, unsigned long b)
{
    unsigned t = a;

    t += 7;
    return (unsigned long)t + b;
}
"""

SLOWER_FOLD_CODE = [
    "push ix", "ld ix,0", "add ix,sp", "ld hl,-2", "add hl,sp", "ld sp,hl",
    "ld l,(ix+4)", "ld h,(ix+5)", "ld de,7", "add hl,de", "ld de,0",
    "ld a,l", "add a, (ix+6)", "ld l,a", "ld a,h", "adc a, (ix+7)", "ld h,a",
    "ld a,e", "adc a, (ix+8)", "ld e,a", "ld a,d", "adc a, (ix+9)", "ld d,a",
    "ld sp,ix", "pop ix", "ret",
]

FLAGS = ((), ("-fno-narrow",))

# The tgenedge `divide` shape at function scope: the widening of `r` sits between the
# product and the add, so the product was parked in a frame slot and added through a
# reload and an `inc de` carry handoff. Folded, the add widens `r` itself in DE:HL.
WIDE_ADD = """unsigned long wide_add(unsigned q, unsigned r)
{
    return (unsigned long)q * 1000UL + (unsigned long)r;
}
"""


@unittest.skipUnless(DCC.is_file(), "built dcc required")
class ConversionFoldTests(unittest.TestCase):
    def function_code(self, source, name, flags):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
            (Path(work) / "t.c").write_text(source)
            done = subprocess.run([str(DCC), "-I", str(ROOT), *flags, "t.c", "-o", "t.mac"], cwd=work,
                                  text=True, capture_output=True, check=False, timeout=60)
            self.assertEqual(done.returncode, 0, done.stderr)
            lines = [line.split(";", 1)[0].strip() for line in (Path(work) / "t.mac").read_text().splitlines()]
        lines = [line for line in lines if line]
        first = lines.index("_%s:" % name) + 1
        return lines[first:lines.index("ret", first) + 1]

    def test_function_scope_byte_widening_leaves_no_slot_round_trip(self):
        for flags in FLAGS:
            with self.subTest(flags=flags):
                code = self.function_code(SLOT_ROUND_TRIP, "hides_param", flags)
                self.assertEqual([line for line in code if "(ix-" in line], [], code)

    def test_slower_fold_is_rejected(self):
        for flags in FLAGS:
            with self.subTest(flags=flags):
                self.assertEqual(self.function_code(SLOWER_FOLD, "add_wide", flags), SLOWER_FOLD_CODE)

    def test_widening_folds_into_long_add(self):
        for flags in FLAGS:
            with self.subTest(flags=flags):
                code = self.function_code(WIDE_ADD, "wide_add", flags)
                self.assertEqual([line for line in code if "(ix-" in line], [], code)
                self.assertNotIn("inc de", code)
                self.assertIn("adc hl,bc", code)


if __name__ == "__main__":
    unittest.main()
