"""A tie between two candidates goes to the one dccpeep leaves cheaper."""
from pathlib import Path
import os
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless((ROOT / 'dcc').is_file(), 'built dcc required')
class CostTieTests(unittest.TestCase):
    def test_overwritten_stores_do_not_decide_a_tie(self):
        done = subprocess.run([str(ROOT / 'dcc'), '-I', str(ROOT), '-fstack-check', '-ffloatio', '-flongio',
                               str(ROOT / 'tests/tarrtd.c'), '-o', os.devnull],
                              env=dict(os.environ, DCC_MIR_COST_REPORT='1'),
                              check=True, capture_output=True, text=True, timeout=60)
        chosen = re.search(r'cost-selected function=main candidate=(\S+)', done.stdout + done.stderr)
        # spilled-rhs-forward has the same estimate and is 1287 cycles slower after dccpeep.
        self.assertEqual(chosen.group(1), 'spilled-all-no-prepack')


if __name__ == '__main__':
    unittest.main()
