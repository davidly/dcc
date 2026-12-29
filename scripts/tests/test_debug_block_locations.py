"""With -gline, a block variable keeps its own debug location when an object
before it leaves the object table because its address is taken (BUG-349)."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = """\
int g(int *);
int go(int n)
{
    if (n > 0) {
        int taken = n;
        int early = n + 1;
        int late;

        g(&taken);
        late = early * 3;
        g(&late);
        early = g(&n) + taken;
        return late + early + g(&late);
    }
    return n;
}
"""
LOCATION = re.compile(r';@dcc-loc "[^"]+" "(\w+)" (-?\d+) (\w+) (-?\d+)')


class DebugBlockLocationTests(unittest.TestCase):
    def test_removed_objects_do_not_shift_the_locations(self):
        with tempfile.TemporaryDirectory() as work:
            source = Path(work) / "t.c"
            output = Path(work) / "t.mac"
            source.write_text(SOURCE)
            subprocess.run([str(ROOT / "dcc"), "-gline", str(source), "-o", str(output)],
                           check=True, capture_output=True)
            found = {}
            for name, declared, kind, detail in LOCATION.findall(output.read_text()):
                found.setdefault(name, set()).add((kind, int(detail) - int(declared) if kind == "frame" else 0))
        # Variables whose address is taken live in their own bytes throughout.
        self.assertEqual(found["taken"], {("frame", 0)})
        self.assertEqual(found["late"], {("frame", 0)})
        # The other one is not: it has a location only where it holds a value.
        self.assertIn(("out", 0), found["early"])


if __name__ == "__main__":
    unittest.main()
