"""Keep cache optimizations profitable while checking live machine values."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless((ROOT / 'dccpeep').is_file(), 'built dccpeep required')
class CacheLivenessTests(unittest.TestCase):
    def optimize(self, source):
        with tempfile.TemporaryDirectory(prefix='dcc-cache-liveness-') as directory:
            folder = Path(directory)
            source_path = folder / 'IN.MAC'
            output_path = folder / 'OUT.MAC'
            source_path.write_text(source)
            subprocess.run([str(ROOT / 'dccpeep'), '-closed-program',
                            str(source_path), str(output_path)],
                           check=True, capture_output=True, text=True, timeout=30)
            return output_path.read_text()

    def field_source(self, tail, between='', void=False):
        return ('''; static function field
_field:
;@dcc.frame-cacheable
''' + (';@dcc.return-void\n' if void else '') + '''
push ix
ld ix,0
add ix,sp
ld hl,(_root)
ld de,12
add hl,de
ld a,(hl)
ld (_first),a
ld hl,0
ld (_between),hl
''' + between + '''
ld hl,(_root)
ld de,12
add hl,de
ld a,(hl)
ld (_second),a
''' + tail + '''
ld sp,ix
pop ix
ret
end
''')

    def test_field_cache_survives_stack_argument_calls(self):
        output = self.optimize(self.field_source('call _consume'))
        self.assertIn('global_word_cache_store_field', output)
        self.assertIn('global_word_cache_load_field', output)

    def test_field_cache_survives_opaque_instructions_and_preserved_bc(self):
        for instruction in ('bit 7,h', 'rlca', 'ex (sp),hl',
                            'call __smf', 'call __mulu',
                            'call __mods', 'call __sdivmod'):
            with self.subTest(instruction=instruction):
                output = self.optimize(self.field_source(
                    'ld de,(_operand)\n' + instruction + '\ncall _consume'))
                self.assertIn('global_word_cache_load_field', output)

    def test_field_cache_respects_bc_reads_on_either_branch(self):
        for tail in ('ld (_sink),bc\ncall _consume',
                     'jp z,Luse\ncall _consume\njp Ldone\n'
                     'Luse:\nld (_sink),bc\nLdone:\ncall _consume',
                     'call __mulu\nld (_sink),bc\ncall _consume',
                     'call __unknown'):
            with self.subTest(tail=tail):
                output = self.optimize(self.field_source(tail))
                self.assertNotIn('global_word_cache_store_field', output)

    def test_field_cache_keeps_de_return_values_and_observed_carry(self):
        # A cached address is stored in BC once; the second access reads (bc).
        uncached = self.optimize(self.field_source(''))
        self.assertNotIn('global_word_cache_store_field', uncached)
        self.assertEqual(uncached.count('add hl,de'), 2)
        cached = self.optimize(self.field_source('', void=True))
        self.assertIn('global_word_cache_store_field', cached)
        self.assertEqual(cached.count('add hl,de'), 1)
        self.assertIn('ld a,(bc)', cached)
        output = self.optimize(self.field_source(
            'jp c,Lcarry\ncall _consume\nLcarry:\ncall _consume'))
        self.assertNotIn('global_word_cache_store_field', output)
        self.assertEqual(output.count('add hl,de'), 2)

    def test_exchange_tracks_values_into_the_other_register_pair(self):
        output = self.optimize(self.field_source(
            'ex de,hl\nld (_sink),hl\ncall _consume'))
        self.assertNotIn('global_word_cache_load_field', output)

    def test_partial_bc_overwrite_keeps_the_other_byte_live(self):
        for tail in ('ld b,0\nld (_sink),bc\ncall _consume',
                     'ld c,0\nld (_sink),bc\ncall _consume'):
            with self.subTest(tail=tail):
                self.assertNotIn('global_word_cache_store_field',
                                 self.optimize(self.field_source(tail)))

    def test_iy_cache_survives_calls_but_keeps_observed_a_live(self):
        source = (ROOT / 'tests/dccpeep/ix-pointer-to-iy.in.mac').read_text()
        source = source[source.index('; static function wide'):]
        for tail, accepted in (('call _consume', True),
                               ('ld (_sink),a\ncall _consume', False),
                               ('call __unknown', False)):
            with self.subTest(tail=tail):
                output = self.optimize(source.replace('ld a,e\nor a', tail))
                self.assertEqual('mutable_ix_pointer_to_iy_abi' in output,
                                 accepted)


if __name__ == '__main__':
    unittest.main()
