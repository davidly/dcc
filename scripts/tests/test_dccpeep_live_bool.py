"""Folds of Boolean tests and HL saves keep a value that later code reads."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
TEST = ' ld a,h\n or l\n jp nz, LT\n'
FOLDS = {
    'bool_branch': ' cp c\n jp nz, L1\n ld hl,1\n jp L2\nL1:\n ld hl,0\nL2:\n' + TEST,
    'and1_bool': ' ld l,(ix+8)\n ld h,(ix+9)\n ld de,1\n ld a,h\n and d\n ld h,a\n ld a,l\n and e\n ld l,a\n' + TEST,
    'bool_suffix': ' jp c, L1\n ld hl,1\n jp L2\nL1:\n ld hl,0\nL2:\n' + TEST,
    'const_bool': ' ld hl,1\n' + TEST,
    'cp_hl_bool': ' cp (hl)\n jp z, L1\n ld hl,0\n jp L2\nL1:\n ld hl,1\nL2:\n' + TEST,
}
READ = ' ld (_v),hl\n'
KILL = ' ld hl,5\n ld (_w),hl\n ld de,7\n ld (_x),de\n'


@unittest.skipUnless((ROOT / 'dccpeep').is_file(), 'built dccpeep required')
class LiveBooleanTests(unittest.TestCase):
    def optimize(self, body):
        with tempfile.TemporaryDirectory(prefix='dcc-live-bool-', dir=ROOT / 'build') as folder:
            source, output = Path(folder) / 'IN.MAC', Path(folder) / 'OUT.MAC'
            source.write_text('; function f\npublic _f\n_f:\n push ix\n ld ix,0\n add ix,sp\n' + body +
                              ' ld sp,ix\n pop ix\n ret\n end\n')
            subprocess.run([str(ROOT / 'dccpeep'), str(source), str(output)], check=True,
                           capture_output=True, text=True, timeout=30)
            return [line.split(';')[0].strip() for line in output.read_text().splitlines()]

    def test_boolean_read_only_at_the_jump_target_is_kept(self):
        for name, fold in FOLDS.items():
            with self.subTest(fold=name):
                lines = self.optimize(fold + KILL + ' jp LE\nLT:\n' + READ + 'LE:\n')
                store = lines.index('ld (_v),hl')
                self.assertTrue({'ld hl,1', 'inc l', 'ld h,a', 'ld l,a'} & set(lines[:store]), lines)

    def test_unread_boolean_is_folded(self):
        for name, fold in FOLDS.items():
            with self.subTest(fold=name):
                lines = self.optimize(fold + KILL + ' jp LE\nLT:\n ld hl,6\n ld (_v),hl\n ld de,8\n ld (_x),de\nLE:\n')
                self.assertNotIn('or l', lines)

    def test_dead_save_of_hl_is_deleted(self):
        inner = ' push hl\n ld hl,(_v)\n add hl,de\n add hl,bc\n ld (_v),hl\n pop hl\n'
        self.assertNotIn('push hl', self.optimize(inner + KILL))
        for name, body in (
                ('read later', inner + ' ld (_w),hl\n'),
                ('read at a jump target', inner + ' or a\n jp z, LT\n' + KILL + ' jp LE\nLT:\n ld (_w),hl\nLE:\n'),
                ('stack pointer read', ' push hl\n ld hl,2\n add hl,sp\n ld (_v),hl\n pop hl\n' + KILL),
                ('call between', ' push hl\n call _g\n pop hl\n' + KILL)):
            with self.subTest(case=name):
                output = self.optimize(body)
                self.assertTrue('push hl' in output, output)

    def test_jump_out_of_the_function_needs_every_register(self):
        """A call behind a test that became a conditional jump (BUG-426, BUG-429)."""
        save = ' ld hl,(_v)\n push hl\n or a\n sbc hl,de\n pop hl\n jp z, __mulu\n' + KILL
        self.assertIn('push hl', self.optimize(save))
        test = (' ld a,(hl)\n inc hl\n ld h,(hl)\n ld l,a\n ld a,l\n sub 2\n ld a,h\n rla\n ccf\n rra\n'
                ' sbc a,128\n jp c, _fq1\n ld hl,10\n ret\n')
        self.assertIn('ld l,a', self.optimize(test))


if __name__ == '__main__':
    unittest.main()
