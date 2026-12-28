"""With -gline, a parameter's debug location is its slot relative to the emitted IX."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# One function that pushes IY before its frame, and one whose allocation uses
# IY without pushing it.
SOURCES = ("tgcdphi.c", "adaint.c")
LOCATION = re.compile(r';@dcc-loc "[^"]+" "\w+" (\d+) frame (-?\d+)')


class DebugParameterLocationTests(unittest.TestCase):
    def test_offset_counts_iy_only_when_the_prologue_pushes_it(self):
        shifts = set()
        with tempfile.TemporaryDirectory() as work:
            output = Path(work) / "t.mac"
            for name in SOURCES:
                subprocess.run([str(ROOT / "dcc"), "-gline", "-I", str(ROOT), str(ROOT / "tests" / name), "-o", str(output)],
                               check=True, capture_output=True)
                shifts |= self.check(output.read_text())
        self.assertEqual(shifts, {0, 2})

    def check(self, text):
        seen = set()
        for function in text.split(";@dcc-func-begin")[1:]:
            prologue, frame, body = function.partition("\tpush ix\n")
            if not frame:
                continue
            shift = 2 if "\tpush iy\n" in prologue else 0
            for declared, offset in LOCATION.findall(body):
                self.assertEqual(int(offset) - int(declared), shift, function[:60])
                seen.add(shift)
        return seen


if __name__ == "__main__":
    unittest.main()
