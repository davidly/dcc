"""The jumps of an exact kernel stay in its function (BUG-428).

The labels of a kernel are arguments of a long format. One argument in the wrong
place makes a jump to a label of another function, which the assembler accepts."""

import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DCC = ROOT / ("dcc.exe" if sys.platform == "win32" else "dcc")


@unittest.skipUnless(DCC.is_file(), "built dcc required")
class KernelLabelTests(unittest.TestCase):
    def test_jumps_of_wumpus_stay_in_their_function(self):
        with tempfile.TemporaryDirectory(prefix="dcc-labels-", dir=ROOT / "build") as folder:
            output = Path(folder) / "OUT.MAC"
            subprocess.run([str(DCC), str(ROOT / "tests" / "wumpus.c"), "-o", str(output)],
                           check=True, capture_output=True, text=True, timeout=60)
            text = output.read_text()
        bodies = re.findall(r"^;@dcc\.lto begin (\S+)\n(.*?)^;@dcc\.lto end", text, re.M | re.S)
        self.assertGreater(len(bodies), 20)
        for name, body in bodies:
            labels = set(re.findall(r"^(L\d+):", body, re.M))
            jumps = set(re.findall(r"^\s*(?:jp|jr|djnz)\s+(?:\w+,\s*)?(L\d+)\b", body, re.M))
            self.assertEqual(jumps - labels, set(), name)


if __name__ == "__main__":
    unittest.main()
