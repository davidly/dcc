"""Frame stores that a pointer or a volatile read can see are kept."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless((ROOT / 'dccpeep').is_file(), 'built dccpeep required')
class DeadStoreTests(unittest.TestCase):
    def optimize(self, body, notes=';@dcc.frame-cacheable\n'):
        source = ('; static function word\n_word:\n' + notes +
                  'push ix\nld ix,0\nadd ix,sp\npush hl\npush hl\n' + body +
                  '\nld sp,ix\npop ix\nret\nend\n')
        return self.optimize_text(source)

    def optimize_text(self, source):
        with tempfile.TemporaryDirectory(prefix='dcc-dead-stores-') as directory:
            before = Path(directory) / 'IN.MAC'
            after = Path(directory) / 'OUT.MAC'
            before.write_text(source)
            subprocess.run([str(ROOT / 'dccpeep'), str(before), str(after)],
                           check=True, capture_output=True, text=True, timeout=30)
            return [line.split(';')[0].strip() for line in after.read_text().splitlines()]

    STORES = 'ld (ix-2),1\nld (ix-2),2\nld (ix-2),3'

    def test_volatile_slots_keep_every_store(self):
        kept = self.optimize(self.STORES, ';@dcc.volatile-local -2:1\n')
        self.assertEqual(sum('(ix-2),' in line for line in kept), 3)
        other = self.optimize(self.STORES + '\nld a,(ix-2)\nld (_byte),a', ';@dcc.volatile-local -4:1\n')
        self.assertEqual(sum('ld (ix-2),' in line for line in other), 1)

    def test_a_block_copy_reads_the_objects_a_pointer_reaches(self):
        body = ('push ix\npop hl\nld de,-4\nadd hl,de\nld (_ptr),hl\npush hl\nld (ix-4),1\nld (ix-3),0\n'
                'pop hl\nld de,_copy\nld bc,2\nldir\nld (ix-4),2\nld (ix-3),0\nld hl,(_ptr)\nld a,(hl)\nld (_byte),a')
        text = self.optimize(body, ';@dcc.frame-cacheable\n;@dcc.frame-objects -4:2\n')
        self.assertTrue(any('(ix-4),1' in line for line in text), text)

    def test_an_address_formed_later_in_a_loop_keeps_earlier_stores(self):
        body = ('L1:\nld (ix-4),1\nld (ix-3),0\nld hl,(_ptr)\nld a,(hl)\nld (_byte),a\nld (ix-4),2\n'
                'push ix\npop hl\nld de,-4\nadd hl,de\nld (_ptr),hl\nld a,(_more)\nor a\njp nz,L1')
        text = self.optimize(body, ';@dcc.frame-cacheable\n;@dcc.frame-objects -4:2\n')
        self.assertTrue(any('(ix-4),1' in line for line in text), text)

    def compile(self, source):
        with tempfile.TemporaryDirectory(prefix='dcc-dead-stores-') as directory:
            program, before, after = (Path(directory) / name for name in ('T.C', 'IN.MAC', 'OUT.MAC'))
            program.write_text(source)
            for command in (['dcc', str(program), '-o', str(before)], ['dccpeep', str(before), str(after)]):
                subprocess.run([str(ROOT / command[0])] + command[1:], check=True,
                               capture_output=True, text=True, timeout=30)
            return after.read_text()

    def test_a_volatile_member_keeps_every_store(self):
        text = self.compile('struct V { char n; volatile unsigned char r; };\n'
                            'struct N { int k; struct V v[2]; };\n'
                            'void a(void) { struct V s; s.r = 201; s.r = 202; }\n'
                            'void b(struct V s) { s.r = 203; s.r = 204; }\n'
                            'void c(void) { struct N s; s.v[1].r = 205; s.v[1].r = 206; }\n'
                            'int main(void) { return 0; }\n')
        for value in range(201, 207):
            self.assertIn(',%d' % value, text)

    def test_each_volatile_read_is_kept(self):
        text = self.compile('struct V { volatile unsigned w; };\nextern void use(void *);\n'
                            'int a(void) { volatile unsigned w; use((void *)&w); return w - w; }\n'
                            'int b(void) { struct V s; use(&s); return s.w - s.w; }\n'
                            'int main(void) { return 0; }\n')
        for name in 'ab':
            body = text.split('_%s:' % name)[1].split('ret\n')[0]
            self.assertEqual(body.count(',(ix-2)'), 2, body)

    def iy_function(self, body):
        text = self.optimize_text('_f:\npush iy\npush ix\nld ix,0\nadd ix,sp\npush hl\n' + body +
                                  '\nld sp,ix\npop ix\npop iy\nret\nend\n')
        return 'push iy' in text

    def test_an_unused_iy_save_goes_unless_the_frame_address_is_taken(self):
        self.assertFalse(self.iy_function('ld a,(_x)\nld (ix-1),a\ncall _g\nld a,(ix-1)\nld (_x),a'))
        self.assertTrue(self.iy_function('push ix\npop hl\nld de,6\nadd hl,de\nld a,(hl)\nld (_x),a\ncall _g'))

    def test_a_saved_iy_moves_the_volatile_slots(self):
        text = self.compile('''struct A { int a, b, c; char d; };
struct A mk(int x, int y);
typedef struct A (*F)(int, int);
int pr(int a, int b, int c, int d, int e) { return a + b * 2 + c * 3 + d + e; }
int f0(int n) {
    volatile struct { int a, b; } z; int k[2] = {1, 2}; struct A x, y; F f = mk; struct A *p = &x; int r;
    x = f(n, 4); y = f(n + 1, 5);
    { int *q = k; z.a = 201; z.a = 202; z.b = 1; z.a = 2; k[1] = 5; r = q[1]; k[1] = 6; r += q[1] * 10; k[1] = 7; }
    r += pr(x.a, x.b, y.a, y.b, p->c); r += pr(x.a, x.b, y.a, y.b, p->c);
    x = y; p = &y; *p = mk(8, 9);
    while (n--) { x.a += p->b; p->b = x.c; }
    return r + x.a + y.b + k[1] + z.a + z.b;
}
int main(void) { return f0(5); }
struct A mk(int x, int y) { struct A r = {x, y, 3, 1}; return r; }
''')
        self.assertIn('push iy', text)
        self.assertIn(',201', text)
        self.assertIn(',202', text)

    def test_a_private_range_does_not_free_the_next_parameter(self):
        """A parameter's range covers the first word of the next one (BUG-399)."""
        body = ('push ix\npop hl\nld de,12\nadd hl,de\nld (_ptr),hl\nld (ix+4),1\nld (ix+8),2\n'
                'ld hl,(_ptr)\ndec hl\ndec hl\ndec hl\ndec hl\nld a,(hl)\nld (_byte),a')
        text = self.optimize(body, ';@dcc.frame-cacheable\n;@dcc.frame-objects 4:6 8:8\n;@dcc.frame-private 4:6\n')
        self.assertTrue(any('(ix+8),2' in line for line in text), text)
        self.assertFalse(any('(ix+4),1' in line for line in text), text)

    def test_an_address_in_a_private_range_escapes_what_lies_above(self):
        """Also where the range of the parameter before it overlaps (BUG-399)."""
        body = ('push ix\npop hl\nld de,10\nadd hl,de\nld (_ptr),hl\nld (ix+127),5\n'
                'ld hl,(_ptr)\nld de,117\nadd hl,de\nld a,(hl)\nld (_byte),a')
        text = self.optimize(body, ';@dcc.frame-cacheable\n;@dcc.frame-objects 4:8 10:121\n'
                                   ';@dcc.frame-private 10:121\n')
        self.assertTrue(any('(ix+127),5' in line for line in text), text)

    def test_an_unused_local_is_in_no_note(self):
        """Its frame bytes belong to the next local (BUG-396)."""
        source = ('struct R { char c[20]; };\n'
                  'int f(void) { struct R unused; volatile int gone[6]; int a[14] = { 1, 2 }, *p = a; return p[13]; }\n'
                  'int main(void) { return f(); }\n')
        with tempfile.TemporaryDirectory(prefix='dcc-dead-stores-') as directory:
            program, output = Path(directory) / 'T.C', Path(directory) / 'T.MAC'
            program.write_text(source)
            for option in ([], ['-gline'], ['-g']):
                subprocess.run([str(ROOT / 'dcc'), *option, str(program), '-o', str(output)], check=True,
                               capture_output=True, text=True, timeout=30)
                text = output.read_text()
                with self.subTest(option=option):
                    self.assertIn(';@dcc.frame-objects -28:28\n', text)
                    for absent in ('frame-private', 'volatile-local', '"unused"', '"gone"'):
                        self.assertNotIn(absent, text)

    def test_an_unused_array_with_a_common_name_has_no_debug_record(self):
        """Three uses of a member of the same name do not keep it (BUG-396)."""
        source = ('struct S { int len; };\n'
                  'int f(struct S *p) { int len[6]; int i = 1; p->len += i; p->len += 2; return p->len; }\n'
                  'int main(void) { struct S s; s.len = 1; return f(&s); }\n')
        with tempfile.TemporaryDirectory(prefix='dcc-dead-stores-') as directory:
            program, output = Path(directory) / 'T.C', Path(directory) / 'T.MAC'
            program.write_text(source)
            subprocess.run([str(ROOT / 'dcc'), '-gline', str(program), '-o', str(output)], check=True,
                           capture_output=True, text=True, timeout=30)
            text = output.read_text()
        self.assertNotIn('"_f" "len"', text)
        self.assertIn(';@dcc-var "_f" "i"', text)
        self.assertIn(';@dcc-var-end "_f" "i"', text)


if __name__ == '__main__':
    unittest.main()
