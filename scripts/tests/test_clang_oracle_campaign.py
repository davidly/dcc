"""Preserve the distinct findings and controls from seeds 70001-120000."""
from pathlib import Path
import runpy
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
try:
    import clang_oracle_gen as integer
    import clang_oracle_float_gen as floating
    import clang_oracle_frontend_gen as frontend
finally:
    sys.path.pop(0)


# Constructs added after the seeds below were found; with them off a seed
# still names the program it named then.
INTEGER_ADDED = frozenset({'bigobj', 'stride', 'xcall', 'ptrforms', 'fntab',
                           'wideswitch', 'backgoto', 'shadow', 'noinit'}) | frozenset(
                               integer.EXTENDED)
FLOAT_ADDED = frozenset({'fswitch', 'fdo', 'fbrk', 'fviaptr', 'frec', 'fmixcmp', 'fpun',
                         'shadow'}) | frozenset(floating.EXTENDED)


class CampaignSteeringTests(unittest.TestCase):
    def test_original_integer_seeds_keep_optional_steering(self):
        # The original seeds predate the new optional generator constructs.
        original_off = INTEGER_ADDED | {'union', 'comma', 'pdiff', 'varargs'}
        for seed in (70940, 86893, 91438, 108843):
            with self.subTest(seed=seed):
                program = integer.generate(seed, off=original_off | {
                    'initinterpret', 'bfunsignedshift'})
                self.assertFalse(integer.known_shapes(program))

    def test_unsigned_initializer_positive_constant_keeps_optional_steering(self):
        generator = integer.Gen(0, off={'initinterpret'})
        source = integer.mk_const(88, integer.U32)
        init, assignment = generator.initialiser(None, integer.I32, source, 'local')
        self.assertIs(assignment, source)
        self.assertIs(integer.ty(init), integer.I32)
        self.assertFalse(integer.initializer_reinterprets(
            integer.mk_const(88, integer.I32), integer.I32))

    def test_float_seeds_are_detected_before_and_absent_after_steering(self):
        # Pointer-access sequencing changed historical seed 77632; 82776
        # still supplies a positive division-by-zero steering control.
        for seed, feature in ((82776, 'fconstdivzero'),
                              (94893, 'fupdatepair')):
            with self.subTest(seed=seed):
                original = floating.generate(seed, off=FLOAT_ADDED)
                original.off = frozenset({feature})
                self.assertIn(feature, floating.known_shapes(original))
                steered = floating.generate(seed, off=FLOAT_ADDED | {feature})
                self.assertFalse(floating.known_shapes(steered))

    def test_historical_division_seed_still_accepts_steering(self):
        program = floating.generate(77632, off=frozenset({'fconstdivzero'}))
        self.assertFalse(floating.known_shapes(program))

    def test_literal_zero_divisors_are_detected_in_constant_float_expressions(self):
        for zero in (0.0, -0.0):
            with self.subTest(zero=zero):
                numerator = floating.E('un', [floating.E('const', a=0.001, t=floating.F32)], '-')
                denominator = floating.E('const', a=zero, t=floating.F32)
                expression = floating.E('bin', [numerator, denominator], '/')
                self.assertTrue(floating.float_const_div_zero(expression))

    def test_fixed_campaign_shapes_are_enabled_with_off_known(self):
        for generator, features in (
                (integer, ('initinterpret', 'bfunsignedshift', 'tabwideindex',
                           'ptrwideoffset', 'blockinitsfx', 'shadowtype')),
                (floating, ('finitinterpret', 'fconstdivzero', 'fupdatepair',
                            'blockinitsfx', 'shadowtype'))):
            for feature in features:
                with self.subTest(generator=generator.__name__, feature=feature):
                    self.assertIn(feature, generator.FEATURES)
                    self.assertNotIn(feature, generator.KNOWN_BUGS)
                    for mode_bugs in generator.MODE_BUGS.values():
                        self.assertNotIn(feature, mode_bugs)

    def test_nonzero_and_variable_float_denominators_remain_eligible(self):
        numerator = floating.E('const', a=0.001, t=floating.F32)
        for denominator in (floating.E('const', a=1.0, t=floating.F32),
                            floating.E('var', a=floating.Decl('x', floating.F32, 'local'))):
            expression = floating.E('bin', [numerator, denominator], '/')
            self.assertFalse(floating.float_const_div_zero(expression))

    def test_scalar_float_updates_are_not_steered(self):
        operands = [floating.E('incdec', [floating.E('var', a=floating.Decl(
            name, floating.F32, 'global'))], ('++', False)) for name in ('x', 'y')]
        self.assertFalse(floating.float_update_pair(floating.E('bin', operands, '>')))


class FrontendProbeTests(unittest.TestCase):
    def test_default_campaign_keeps_main_seeds_and_reports_frontend_failure(self):
        driver = Path(__file__).resolve().parents[1] / 'clang-oracle-fuzz.py'
        with mock.patch.object(sys, 'path', sys.path.copy()):
            run_campaign = runpy.run_path(str(driver))['run_campaign']
        # more seeds than the frontend generator has families to rotate through
        seeds = list(range(120001, 120031))
        args = SimpleNamespace(gen='int', seeds='120001-120030', work=Path('work'),
                               frontend_off=frozenset({'pp-unsigned'}))
        fuzz = mock.Mock(side_effect=(1, 0))
        with mock.patch.dict(run_campaign.__globals__, {'fuzz': fuzz}):
            self.assertEqual(run_campaign(args, seeds), 1)
        probe_args, probe_seeds = fuzz.call_args_list[0].args
        self.assertEqual(probe_args.gen, 'frontend')
        self.assertEqual(probe_args.work, args.work / 'frontend')
        self.assertEqual(probe_args.off, args.frontend_off)
        # one seed for each family the frontend generator rotates through
        self.assertEqual(probe_seeds, list(range(
            120001, 120001 + len(frontend.BROAD_GENERATORS))))
        fuzz.assert_called_with(args, seeds)

    def test_each_preprocessor_family_covers_both_branches_on_each_route(self):
        observed = {}
        for seed in range(1, 9):
            program = frontend.generate(seed, off=frontend.FEATURES - {'pp-unsigned', 'pp-macro'})
            for probe in program.probes:
                observed.setdefault(probe.name, set()).add(probe.expected[0])
                self.assertEqual('#include' in '\n'.join(probe.prelude),
                                 probe.name.endswith('-include'))
        self.assertEqual(observed, {
            f'pp-{family}-{route}': {0, 1}
            for family in ('macro', 'unsigned')
            for route in ('if', 'elif', 'include')
        })

    def test_literal_cases_stay_reproducible_when_preprocessor_cases_are_disabled(self):
        full = frontend.generate(1)
        literals = frontend.generate(1, off=frontend.FEATURES - {'literal-types'})
        self.assertEqual(literals.probes, tuple(
            probe for probe in full.probes if probe.name.startswith('literal-')))
        self.assertIn('literal-word-octal 1 1 1\n', literals.expected())
        self.assertIn('literal-word-octal-macro 1 1 1\n', literals.expected())
        direct = next(probe for probe in literals.probes if probe.name == 'literal-word-octal')
        self.assertIn('sizeof(int) != 2', direct.expressions[2])

    def test_consecutive_seeds_rotate_through_all_broader_families(self):
        for seed, family in enumerate(frontend.BROAD_GENERATORS, start=0):
            with self.subTest(family=family):
                full = frontend.generate(seed)
                isolated = frontend.generate(seed, off=frontend.FEATURES - {family})
                self.assertTrue(isolated.probes)
                self.assertEqual(full.probes[-len(isolated.probes):], isolated.probes)
                self.assertEqual(len({p.name for p in full.probes}), len(full.probes))

    def test_seeds_keep_their_earlier_family_without_the_extended_ones(self):
        self.assertLessEqual(frontend.EXTENDED, frozenset(frontend.BROAD_GENERATORS))
        earlier = [f for f in frontend.BROAD_GENERATORS if f not in frontend.EXTENDED]
        for seed in range(2 * len(earlier)):
            family = earlier[seed % len(earlier)]
            with self.subTest(family=family):
                kept = frontend.generate(seed, off=frontend.EXTENDED)
                isolated = frontend.generate(seed, off=frontend.FEATURES - {family})
                self.assertEqual(kept.probes[-len(isolated.probes):], isolated.probes)

    def test_bool_sum_with_an_unsigned_16_bit_operand_is_made_signed(self):
        # A host's 32-bit int keeps 1 + 0xffff nonzero; dcc's 16-bit unsigned sum wraps to 0.
        flag = integer.E('var', a=SimpleNamespace(t=integer.BOOL, storage='local', name='b'))
        generator = integer.Gen(0)
        wide = generator.compound(flag, integer.mk_const(0xffff, integer.U16), '+=')
        self.assertEqual(wide.k[1].op, 'cast')
        self.assertIs(integer.ty(wide.k[1]), integer.I16)
        small = generator.compound(flag, integer.mk_const(5, integer.I16), '+=')
        self.assertEqual(small.k[1].op, 'const')

    def test_bool_sum_of_a_call_result_is_made_signed(self):
        # Seed 1744 added a uint16_t call result to a _Bool local without the cast.
        program = integer.generate(1744, off={'blockptr', 'ptrstep'})
        sums = [node for block in integer.all_blocks(program) for stmt in block.stmts
                for expr in stmt.e if expr is not None for node in integer.nodes(expr)
                if node.op == 'asg' and node.a == '+=' and integer.ty(node.k[0]) is integer.BOOL]
        self.assertTrue(sums)
        self.assertTrue(all(integer.ty(node.k[1]) is not integer.U16 for node in sums))

    def test_vla_sizes_name_an_object_so_dcc_does_not_fold_them(self):
        # A constant size such as `128 << 8` overflows dcc's 16-bit int and is
        # an integer constant expression error there, where clang accepts it.
        for seed in (1032, 2262, 2343, 2369, 2889):
            with self.subTest(seed=seed):
                program = integer.generate(seed)
                sizes = [d.vla for b in integer.all_blocks(program)
                         for d in b.decls if d.vla is not None]
                self.assertTrue(all(not integer.is_constant(size) for size in sizes))

    def test_duffs_device_model_enters_at_the_remainder_and_then_runs_whole_passes(self):
        # case 0 adds 1, case 3 adds 2, case 2 adds 3, case 1 adds 4
        for count, total in ((1, 4), (2, 7), (3, 9), (4, 10), (5, 14), (8, 20), (9, 24)):
            self.assertEqual(frontend.duff_total(count), total)

    def test_folded_expressions_follow_c_and_stay_inside_a_16_bit_int(self):
        # C truncates a quotient toward zero; Python floors it.
        self.assertEqual(frontend.fold_binary('/', -7, 2), -3)
        self.assertEqual(frontend.fold_binary('%', -7, 2), -1)
        self.assertEqual(frontend.fold_binary('%', 7, -2), 1)
        for operator, left, right in (('/', 1, 0), ('%', 1, 0), ('<<', -1, 1), ('>>', 4, 15)):
            with self.assertRaises(frontend.Unfoldable):
                frontend.fold_binary(operator, left, right)
        only = frontend.FEATURES - {'constant-fold'}
        for seed in range(1, 400):
            directive, constant = frontend.generate(seed, off=only).probes
            shared = constant.expected[0]
            # `case shared + 1` must not overflow dcc's int
            self.assertLess(shared, 32767)
            self.assertEqual(constant.expected[4:7], (1, 2, 0))
            self.assertIn(f' == {shared}', '\n'.join(directive.prelude))
            self.assertNotIn('sizeof', '\n'.join(directive.prelude))

    def test_macro_probes_reach_the_redefinition_within_the_argument_limit(self):
        only = frontend.FEATURES - {'macro-expansion'}
        changed = 0
        for seed in range(1, 400):
            probe, = frontend.generate(seed, off=only).probes
            text = '\n'.join(probe.prelude)
            self.assertEqual(text.count('#undef'), 1)
            self.assertEqual(probe.expected[0::2], (1, 1))
            changed += probe.expected[1] != probe.expected[3]
        self.assertGreater(changed, 200)
        # a parameter used twice doubles the expansion at every level
        twice = ('operator', '+', ('parameter', 0), ('parameter', 0))
        macros = {'D': (1, twice)}
        use = ('number', 1)
        sizes = []
        for _ in range(6):
            use = ('use', 'D', (use,), True)
            sizes.append(frontend.expand_size(use, macros))
        self.assertTrue(all(b > 2 * a for a, b in zip(sizes, sizes[1:])))
        self.assertEqual(frontend.expand_value(use, macros, ()), 64)

    def test_export_keeps_nested_include_files_and_rejects_conflicts(self):
        driver = Path(__file__).resolve().parents[1] / 'clang-oracle-fuzz.py'
        with mock.patch.object(sys, 'path', sys.path.copy()):
            write_program = runpy.run_path(str(driver))['write_program']
        program = frontend.generate(9, off=frontend.FEATURES - {'pp-includes'})
        with TemporaryDirectory() as folder:
            source = Path(folder) / 'probe.c'
            write_program(program, source, export=True)
            self.assertEqual(len(program.headers()), 2)
            for name, body in program.headers():
                self.assertEqual(source.with_name(name).read_text(), body)
            header = source.with_name(program.headers()[0][0])
            header.write_text('existing file')
            with self.assertRaises(FileExistsError):
                write_program(program, source, export=True)
            self.assertEqual(header.read_text(), 'existing file')


class DriverExtensionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        driver = Path(__file__).resolve().parents[1] / 'clang-oracle-fuzz.py'
        with mock.patch.object(sys, 'path', sys.path.copy()):
            cls.driver = runpy.run_path(str(driver))

    def test_modes_add_debug_and_no_narrow_builds_to_production(self):
        select = self.driver['select_configs']
        production = [c.name for c in select('production')]
        modes = select('modes')
        self.assertEqual([c.name for c in modes],
                         production + ['debug', 'nonarrow', 'nonarrow-peep'])
        options = {c.name: (c.options, c.peep) for c in modes}
        self.assertEqual(options['debug'], (('dcc-debug=true',), False))
        self.assertEqual(options['nonarrow'], (('dcc-no-narrow=true',), False))
        self.assertEqual(options['nonarrow-peep'], (('dcc-no-narrow=true',), True))
        self.assertTrue(all(not options[name][0] for name in production))
        self.assertLessEqual(set(integer.MODE_BUGS), {c.name for c in select('all')})
        self.assertEqual(set(integer.MODE_BUGS), set(floating.MODE_BUGS))

    def test_failures_group_by_cause_and_a_silent_compiler_exit_is_a_crash(self):
        group = self.driver['failure_class']
        brace = group('COMPILE', "107: error DCC-E0902: constant initializer expected near '{'")
        self.assertEqual(brace, group('COMPILE', "53: error DCC-E0902: constant initializer "
                                                 "expected near '{'"))
        self.assertIn("DCC-E0902: constant initializer expected near '{'", brace)
        # punctuation tells constructs apart; a name or a number does not
        self.assertNotEqual(brace, group('COMPILE', "53: error DCC-E0902: constant initializer "
                                                    "expected near '.'"))
        self.assertEqual(group('COMPILE', "9: error DCC-E1103: expected '}' near 'g5'"),
                         group('COMPILE', "70: error DCC-E1103: expected '}' near '128'"))
        self.assertEqual(group('COMPILE', '; MIR f0: instruction 683 uses non-dominating v503'),
                         group('COMPILE', '; MIR f12: instruction 7 uses non-dominating v9'))
        self.assertEqual(group('MISMATCH', 'lines 0001 4002'), 'MISMATCH')
        failed = SimpleNamespace(returncode=1, stdout='+ ./dcc t.c\n', stderr=(
            "command failed: './dcc' '-I' '.' 't.c' '-o' 'T.MAC'\n"))
        args = SimpleNamespace(stack=4096, emulator='ntvcm', build_timeout=5, gen='int')
        with TemporaryDirectory() as folder, \
                mock.patch('subprocess.run', return_value=failed):
            kind, detail, _ = self.driver['dcc_run'](
                Path(folder) / 't.c', Path(folder) / 'build', self.driver['CONFIGS']['peep'],
                args)
        self.assertEqual((kind, detail), ('CRASH', 'dcc stopped without a diagnostic'))

    def test_unchecked_builds_are_not_judged_past_the_stack_limit(self):
        run_seed = self.driver['run_seed']
        configs = self.driver['select_configs']('production')
        overflow = 'a\n\n?stack overflow: exceeded by 0x6921 limit 0x1000\n'

        def outcome(unchecked):
            def run(source, build, cfg, args):
                if cfg.stack_check:
                    return 'ok', '', overflow
                return unchecked
            return run

        def run_seed_with(run):
            args = SimpleNamespace(work=Path(folder), keep=True, gen='int', stack=4096)
            with mock.patch.dict(run_seed.__globals__, {
                    'make_program': lambda seed, args: object(),
                    'host_oracle': lambda prog, work: ('a\nb\n', None),
                    'dcc_run': run}), \
                    mock.patch.object(integer, 'known_shapes', return_value=()):
                return run_seed(7, args, configs)[2]

        with TemporaryDirectory() as folder:
            hang = ('RUN-HANG', 'ran past 20 s', '')
            failures = run_seed_with(outcome(hang))
            self.assertEqual({v[0] for v in failures.values()}, {'STACK'})
            self.assertTrue(all(c.stack_check for c in configs if c.name in failures))
            # a hang with every stack check passing is still a failure
            failures = run_seed_with(lambda source, build, cfg, args: (
                'ok', '', 'a\nb\n') if cfg.stack_check else hang)
            self.assertEqual({v[0] for v in failures.values()}, {'RUN-HANG'})

    def test_reducer_keeps_what_tables_and_pointer_initialisers_name(self):
        program = integer.Program(0)
        array = integer.Decl('a', integer.I16, 'global', dims=(4,), init=[1])
        spare = integer.Decl('b', integer.I16, 'global', dims=(4,), init=[1])
        pointer = integer.Decl('gp', integer.PtrType(integer.I16), 'global', init=integer.E(
            'addr', [integer.mk_const(1, integer.I16)], a=(array, 2)))
        pointer.valid = 2
        program.globals += [array, spare, pointer]
        members = [integer.Func('t0_%d' % i, integer.I16, [], 'tab') for i in range(2)]
        unused = integer.Func('h0', integer.I16, [], 'pure')
        table = integer.Table('tab0', members)
        idle = integer.Table('tab1', [integer.Func('t1_0', integer.I16, [], 'tab')])
        test = integer.Func('f0', integer.I16, [], 'test')
        call = integer.E('tcall', [integer.mk_const(0, integer.I16)], a=table)
        read = integer.E('pidx', [integer.mk_const(0, integer.I16)], a=pointer)
        test.body.stmts.append(integer.S('ret', [integer.E('bin', [call, read], '+')]))
        program.funcs += members + idle.funcs + [unused, test]
        program.tables += [table, idle]
        self.assertEqual(self.driver['referenced'](program), {pointer, array})
        prune, = self.driver['Reducer'].without_unused(program)
        self.assertIsNone(prune(program))
        self.assertEqual(program.globals, [array, pointer])
        self.assertEqual(program.funcs, members + [test])
        self.assertEqual(program.tables, [table])
        self.assertIn('static int16_t (*tab0[2])(void) = { t0_0, t0_1 };',
                      integer.render(program))
        self.assertFalse(self.driver['Reducer'].fewer_params(program))
