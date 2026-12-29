"""Word returns, byte widening in DE and high-byte copies keep every live value."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless((ROOT / 'dccpeep').is_file(), 'built dccpeep required')
class WordReturnTests(unittest.TestCase):
    def optimize(self, body, notes=';@dcc.frame-cacheable\n'):
        source = ('; static function word\n_word:\n' + notes +
                  'push ix\nld ix,0\nadd ix,sp\npush hl\npush hl\n' + body +
                  '\nld sp,ix\npop ix\nret\nend\n')
        with tempfile.TemporaryDirectory(prefix='dcc-word-return-') as directory:
            before = Path(directory) / 'IN.MAC'
            after = Path(directory) / 'OUT.MAC'
            before.write_text(source)
            subprocess.run([str(ROOT / 'dccpeep'), str(before), str(after)],
                           check=True, capture_output=True, text=True, timeout=30)
            return [line.split(';')[0].strip() for line in after.read_text().splitlines()]

    BYTE_STORE = ('ld hl,(_target)\npush hl\nld l,(ix+4)\nld h,(ix+5)\nex de,hl\npop hl\n'
                  'ld (hl),e\nld hl,1')

    def test_high_half_of_a_byte_store_is_dropped_only_where_d_is_dead(self):
        word = self.optimize(self.BYTE_STORE, ';@dcc.return-word\n')
        self.assertIn('ld e,(ix+4)', word)
        self.assertNotIn('ld d,(ix+5)', word)
        unknown = self.optimize(self.BYTE_STORE, '')
        self.assertTrue('ld d,(ix+5)' in unknown or 'ld h,(ix+5)' in unknown)

    def test_a_byte_is_widened_in_de(self):
        # DE is stored before the call, which takes its arguments on the stack.
        text = self.optimize('ld a,(_byte)\nld l,a\nld h,0\nex de,hl\nld l,(ix+4)\nld h,(ix+5)\n'
                             'ld (_wide),de\ncall _use\nadd hl,de')
        self.assertNotIn('ex de,hl', text)
        self.assertIn('ld d,0', text)

    HIGH = 'ld l,(ix+5)\nld (ix-1),l\nld l,(ix+4)\nld h,(ix+5)\ncall _use\nld a,(ix-1)\nld (_byte),a'

    def test_a_high_byte_copy_leaves_h_loaded(self):
        text = self.optimize(self.HIGH)
        self.assertIn('ld (ix-1),h', text)
        self.assertEqual(text.count('ld h,(ix+5)'), 1)

    def test_a_frame_that_may_be_volatile_keeps_both_reads(self):
        text = self.optimize(self.HIGH, '')
        self.assertIn('ld (ix-1),l', text)
        self.assertIn('ld h,(ix+5)', text)

    def test_a_copy_onto_the_word_itself_is_kept(self):
        text = self.optimize(self.HIGH.replace('ix-1', 'ix+4'))
        self.assertNotIn('ld (ix+4),h', text)

    def test_a_small_offset_keeps_d_for_a_later_byte_add(self):
        body = 'ld hl,(_word)\nld de,2\nadd hl,de\nld e,(ix-1)\nadd hl,de\nld (_word),hl'
        self.assertIn('ld de,2', self.optimize(body))
        self.assertNotIn('ld de,2', self.optimize(body.replace('ld e,(ix-1)', 'ld e,(ix-1)\nld d,0')))


if __name__ == '__main__':
    unittest.main()
