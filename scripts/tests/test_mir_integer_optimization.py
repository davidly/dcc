"""Target-width arithmetic, typed updates and demanded-bit shift regressions."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[2]
ENV = {**os.environ, "DCC_MIR_REQUIRE_COMPLETE": "1",
       "DCC_MIR_REQUIRE_EMIT": "1", "DCC_MIR_CACHE_VERIFY": "1"}


@unittest.skipUnless((ROOT / "dcc").is_file(), "built dcc required")
class MirIntegerOptimizationTests(unittest.TestCase):
    def compile(self, source, options=()):
        return self.compile_report(source, options)[0]

    def compile_report(self, source, options=()):
        with tempfile.TemporaryDirectory(prefix="dcc-integer-opt-") as directory:
            path = Path(directory)
            source_path = path / "probe.c"
            output_path = path / "PROBE.MAC"
            source_path.write_text(source, encoding="ascii")
            result = subprocess.run(
                [str(ROOT / "dcc"), "-c", "-I", str(ROOT), *options,
                 str(source_path), "-o", str(output_path)],
                env=ENV, capture_output=True, text=True, timeout=30,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return output_path.read_text(encoding="ascii"), result.stderr

    def test_demanded_low_word_multiply_avoids_long_helper(self):
        for typename in ("uint32_t", "int32_t"):
            source = ("#include <stdint.h>\nuint16_t probe(" + typename +
                      " a) { return (uint16_t)(a*3L); }")
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(typename=typename, options=options):
                    assembly = self.compile(source, options)
                    self.assertNotIn("call __lmul", assembly)
        # A second, full-width consumer must prevent modular narrowing.
        source = ("#include <stdint.h>\nuint32_t probe(uint32_t a, uint32_t b) {"
                  " uint32_t product=a*b; return product ^ (uint8_t)product; }")
        self.assertIn("call __lmul", self.compile(source))

    def test_affine_byte_loop_preserves_line_events(self):
        source = ("void probe(unsigned char *p, unsigned char first) {\n"
                  " unsigned char i;\n"
                  " for(i=0;i<11;++i)\n"
                  "  p[i]=first+i;\n"
                  "}\n")
        assembly = self.compile(source, ("-gline",))
        self.assertIn("MIR byte-affine-loop", assembly)
        self.assertRegex(assembly, r';@dcc-line [^\n]+ 4\n')

    def test_affine_byte_loop_keeps_calls_and_volatile_accesses(self):
        body = "unsigned char i; for(i=0;i<11;++i) p[i]=first+i;"
        source = "void probe(unsigned char *p, unsigned char first) { " + body + " }"
        self.assertIn("MIR byte-affine-loop", self.compile(source))
        near_misses = (
            source.replace("unsigned char *p", "volatile unsigned char *p"),
            "extern void observe(void); " + source.replace("p[i]=first+i;",
                "{ p[i]=first+i; observe(); }"),
            source.replace("p[i]=first+i;", "{ p[i]=first+i; ++first; }"),
        )
        for source in near_misses:
            with self.subTest(source=source):
                self.assertNotIn("MIR byte-affine-loop", self.compile(source))

    def test_affine_loop_materializes_live_exit_counter(self):
        for counter in ("unsigned char", "int", "unsigned"):
            source = ("int probe(unsigned char *p, unsigned char first) { " +
                      counter + " i; for(i=3;i<13;++i) p[i]=first+i; return i; }")
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(counter=counter, options=options):
                    self.assertIn("MIR byte-affine-loop", self.compile(source, options))
        # A failure observes the current counter; an escaping call remains ordinary.
        source = ("int probe(const unsigned char *p, unsigned char first) { "
                  "int i; for(i=3;i<13;++i) if(p[i]!=(unsigned char)(first+i)) "
                  "return i; return i; }")
        self.assertIn("MIR byte-affine-loop", self.compile(source))
        with_call = "extern int report(int); " + source.replace("return i; return i;", "return report(i); return i;")
        self.assertNotIn("MIR byte-affine-loop", self.compile(with_call))

    def test_affine_word_counter_and_wrapped_sum(self):
        for counter in ("int", "unsigned"):
            source = ("int probe(const unsigned char *p, unsigned char first) { " +
                      counter + " i; for(i=3;i<13;++i) "
                      "if(p[i]!=(unsigned char)(first+i)) return 0; return 1; }")
            with self.subTest(counter=counter):
                assembly = self.compile(source)
                self.assertIn("MIR byte-affine-loop", assembly)
                # Explicitly wrapped sums must not reject carry.
                loop = assembly.split("MIR byte-affine-loop", 1)[1]
                self.assertNotRegex(loop.split("ret", 1)[0], r"add a,e\n\s*jp c,")
        for start, end in (("13", "13"), ("255", "256")):
            source = ("void probe(unsigned char *p, unsigned char first) { "
                      "unsigned i; for(i=" + start + ";i<" + end +
                      ";++i) p[i]=first+i; }")
            self.assertNotIn("MIR byte-affine-loop", self.compile(source))

    def test_demanded_load_keeps_volatile_and_shared_consumers(self):
        source = ("#include <stdint.h>\n"
                  "uint8_t probe(const uint32_t *p) { return (uint8_t)*p; }")
        narrow = self.compile(source)
        volatile = self.compile(source.replace("const uint32_t", "volatile uint32_t"))
        # The byte-only load does not need the long-value register pair.
        self.assertNotIn("ld e,(hl)", narrow)
        self.assertIn("ld e,(hl)", volatile)
        shared = self.compile("#include <stdint.h>\nuint32_t probe(const uint32_t *p) {"
                              "uint32_t n=*p; return n ^ (uint8_t)n; }")
        self.assertIn("ld e,(hl)", shared)

    def test_auto_byte_predicate_inlining_has_narrow_contract(self):
        predicate = ("static int pred(const unsigned char *p, unsigned char a, "
                     "unsigned char b) { if(*p!=a+b) return 0; return 1; }\n")
        caller = ("int probe(const unsigned char *p, unsigned char a, unsigned char b) "
                  "{ return pred(p,a,b); }")
        self.assertNotIn("; static function pred", self.compile(predicate + caller))
        local = caller.replace("return pred(p,a,b);",
                               "{ unsigned local=b; return pred(p,a,(unsigned char)local); }")
        self.assertNotIn("; static function pred", self.compile(predicate + local))
        cases = (
            predicate.replace("const unsigned char *p", "const volatile unsigned char *p") + caller,
            predicate + caller.replace("unsigned char a,", "unsigned a,"),
            "extern unsigned char once(unsigned char); " + predicate +
                caller.replace("pred(p,a,b)", "pred(p,once(a),b)"),
        )
        for source in cases:
            with self.subTest(source=source):
                assembly = self.compile(source)
                label = re.search(r"; static function pred\n(\w+):", assembly)
                self.assertIsNotNone(label, assembly)
                self.assertRegex(assembly, r"call\s+" + label.group(1) + r"\b")

    def test_sparse_long_constant_products_inline_in_both_orders(self):
        for constant in ("255UL", "257UL", "65535UL", "0x7fffffffUL",
                         "0x80000000UL", "0xffffff01UL", "0xffffffffUL"):
            for expression in ("x * " + constant, constant + " * x"):
                with self.subTest(expression=expression):
                    source = ("#include <stdint.h>\nuint32_t probe(uint32_t x) { return " +
                              expression + "; }")
                    for options in ((), ("-fstack-check",), ("-gline",)):
                        self.assertNotIn("call __lmul", self.compile(source, options))
        for constant in ("1000UL", "32767UL", "3600UL", "0x01010101UL", "0x12345678UL"):
            source = ("#include <stdint.h>\nuint32_t probe(uint32_t x) { return x*" +
                      constant + "; }")
            self.assertIn("call __lmul", self.compile(source))
        source = ("#include <stdint.h>\nuint32_t probe(uint32_t a,uint32_t b) {return a*b;}")
        self.assertIn("call __lmul", self.compile(source))

    def test_nonzero_long_equality_uses_immediates(self):
        for typename in ("int32_t", "uint32_t"):
            for op in ("==", "!="):
                source = ("#include <stdint.h>\nint probe(" + typename +
                          " x) { return x " + op + " 0x12345678UL; }")
                for options in ((), ("-fstack-check",), ("-gline",)):
                    assembly = self.compile(source, options)
                    self.assertNotIn("push de", assembly)
                    self.assertNotIn("ld hl,22136", assembly)

    def test_unsigned_long_byte_bounds_avoid_helpers(self):
        comparisons = ("x<=255UL", "x<256UL", "x>65535UL", "x>=65536UL",
                       "x<=16777215UL", "x<16777216UL")
        for expression in comparisons:
            source = "#include <stdint.h>\nint probe(uint32_t x) { return " + expression + "; }"
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(expression=expression, options=options):
                    assembly = self.compile(source, options)
                    self.assertNotRegex(assembly, r"call __l(?:gu|ku|tu|eu)\b")
        # Signed negatives and bounds with nonzero low bytes need a real compare.
        source = "#include <stdint.h>\nint probe(int32_t x) { return x>65535L; }"
        self.assertNotIn("ld a,e\n\tor d\n\tld hl,0", self.compile(source))

    def test_repeated_wide_predicate_shares_one_comparison(self):
        source = ("#include <stdint.h>\nint probe(uint32_t a,uint32_t b) { int n=0; "
                  "if(a==b)n+=1; if(a!=b)n+=2; if(!(a==b))n+=4; "
                  "if(!(a!=b))n+=8; return n; }")
        for options in ((), ("-fstack-check",), ("-gline",)):
            assembly = self.compile(source, options)
            self.assertLessEqual(assembly.count("xor (ix"), 4)
            self.assertLessEqual(assembly.count("xor l"), 1)

    def test_nested_wide_increment_compare_reads_the_incremented_home(self):
        for typename in ("int32_t", "uint32_t"):
            source = ("#include <stdint.h>\n" + typename + " limit = 3; " +
                      typename + " probe(void) { " + typename +
                      " d = 0, n = 0; int i; for (i = 0; i < 4; ++i) { "
                      "n = limit; do { ++d; } while (d < n); } return d; }")
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(typename=typename, options=options):
                    assembly = self.compile(source, options)
                    home = re.search(r"inc \(ix(-\d+)\)", assembly)
                    self.assertIsNotNone(home, assembly)
                    offset = int(home.group(1))
                    for byte in range(4):
                        self.assertIn("ld a,(ix%+d)" % (offset + byte), assembly)

    def test_block_pointer_consumers_match_resolved_types(self):
        cases = (
            ("signed char", "*q *= 11;"),
            ("signed char", "out = c <= *q;"),
            ("int16_t", "out = c <= *q;"),
        )
        for parameter, expression in cases:
            source = ("#include <stdint.h>\nuint32_t a; int32_t out; "
                      "void probe(" + parameter + " c) { { uint32_t *q = &a; " +
                      expression + " } }")
            control = source.replace("{ { uint32_t", "{ uint32_t").replace(
                " } }", " }")
            for stack in ((), ("-fstack-check",)):
                release = self.code(self.compile(source, stack))
                for debug in ((), ("-gline",), ("-g",)):
                    with self.subTest(parameter=parameter, expression=expression,
                                      stack=stack, debug=debug):
                        actual = self.code(self.compile(source, stack + debug))
                        self.assertEqual(actual, self.code(self.compile(
                            control, stack + debug)))
                        if debug == ("-gline",):
                            self.assertEqual(actual, release)

    def test_block_logical_widening_matches_resolved_assignment(self):
        for target in ("int32_t", "uint32_t"):
            for operator in ("&&", "||"):
                source = ("#include <stdint.h>\nuint32_t out; "
                          "void probe(uint16_t x) { { " + target +
                          " b = 0; b = (--x) " + operator +
                          " 1; out = (uint32_t)b; } }\n")
                control = source.replace("{ { " + target, "{ " + target).replace(
                    "; } }", "; }")
                for options in ((), ("-fstack-check",), ("-gline",),
                                ("-gline", "-fstack-check")):
                    with self.subTest(target=target, operator=operator, options=options):
                        self.assertEqual(self.code(self.compile(source, options)),
                                         self.code(self.compile(control, options)))

    def test_forwarded_byte_logical_widening_keeps_extension(self):
        for target, extensions in (
            ("int8_t", ("ld de,0", "ld a,h\nrlca\nsbc a,a\nld d,a\nld e,a")),
            ("uint8_t", ("ld de,0",)),
        ):
            for expression in ("x && y", "x || y", "(x || y) && (y || x)"):
                source = ("#include <stdint.h>\nuint32_t out; "
                          "void probe(uint16_t x, uint16_t y) { " + target +
                          " b = " + expression + "; out = b; }\n")
                for stack in ((), ("-fstack-check",)):
                    release = self.code(self.compile(source, stack))
                    for debug in ((), ("-gline",), ("-g",)):
                        with self.subTest(target=target, expression=expression,
                                          stack=stack, debug=debug):
                            assembly = self.code(self.compile(source, stack + debug))
                            # Logical results are 0/1 even through int8_t,
                            # so either zero extension or the generic signed
                            # extension is valid for that target.
                            self.assertTrue(any(pattern in assembly for pattern in extensions),
                                            assembly)
                            if debug == ("-gline",):
                                self.assertEqual(assembly, release)

    def test_block_logical_float_assignment_keeps_numeric_conversion(self):
        for operator in ("&&", "||"):
            source = ("#include <stdint.h>\nfloat out; "
                      "void probe(uint16_t x, uint16_t y) { { float b = 0.0f; "
                      "b = x " + operator + " y; out = b; } }\n")
            for stack in ((), ("-fstack-check",)):
                release = self.code(self.compile(source, stack))
                for debug in ((), ("-gline",), ("-g",)):
                    with self.subTest(operator=operator, stack=stack, debug=debug):
                        assembly = self.compile(source, stack + debug)
                        self.assertIn("call __fif", assembly)
                        if debug == ("-gline",):
                            self.assertEqual(self.code(assembly), release)

    def test_dead_scopes_compile_with_debug_and_vla_metadata(self):
        cases = (
            "if (sel) { return 1; { int b = 1; out += b; } } return 0;",
            "if (sel) { return 1; for (unsigned char k = 3; k < 5; ++k) out++; } return 0;",
            "while (sel) { break; { int b = 1; out += b; } } return 0;",
            "if (sel) { goto end; if (sel) { int b = 1; out += b; } } end: return 0;",
            "while (sel) { if (7) continue; { int n = sel + 1; int a[n]; a[0] = 1; } } return 0;",
            "if (sel) { if (7) return 1; { int b = ++out; out += b; } } return 0;",
            "if (sel) { return 1; int b = 1; out += b; return b; } return 0;",
            "if (sel) { if ((int)(-1.0f)) return 1; { float b = 1.0f; out++; } } return 0;",
        )
        for body in cases:
            source = "int sel, out; int probe(void) { " + body + " }"
            release = self.code(self.compile(source))
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(body=body, options=options):
                    actual = self.code(self.compile(source, options))
                    if options == ("-gline",):
                        self.assertEqual(actual, release)

    def test_dead_scope_keeps_label_reentry_and_vla_diagnostics(self):
        source = ("int out; int probe(void) { { goto entry; return 0; "
                  "{ int b; entry: b = 7; out = b; } } return out; }")
        release = self.code(self.compile(source))
        for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
            with self.subTest(options=options):
                actual = self.code(self.compile(source, options))
                if options == ("-gline",):
                    self.assertEqual(actual, release)
        invalid = ("int probe(int n) { { goto entry; return 0; "
                   "{ int a[n]; entry: a[0] = 7; } } return 0; }")
        with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="dead-vla-") as directory:
            path = Path(directory)
            source_path = path / "probe.c"
            source_path.write_text(invalid, encoding="ascii")
            result = subprocess.run(
                [str(ROOT / "dcc"), "-I", str(ROOT), str(source_path),
                 "-o", str(path / "PROBE.MAC")],
                env=ENV, capture_output=True, text=True, timeout=30,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("goto into a variable-length array scope", result.stderr)


    def test_guarded_constant_zero_divisors_remain_runtime_operations(self):
        for op, helper in (("/", "__divs"), ("%", "__mods")):
            source = ("int probe(int run) { if (run) return 1000 " +
                      op + " (1 - 1); return 7; }\n")
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(op=op, options=options):
                    assembly, diagnostics = self.compile_report(source, options)
                    self.assertEqual(diagnostics, "")
                    self.assertIn("call " + helper, assembly)
                    self.assertIn("ld de,0", assembly)
                    self.assertRegex(assembly, r"ld hl,1000")

    def test_static_float_arithmetic_matches_literal_data(self):
        cases = (
            ("(2.5f)", "2.5f"),
            ("-(2.5f)", "-2.5f"),
            ("1.0f + 2.0f * 3.0f", "7.0f"),
            ("(1.0f + 2.0f) * 3.0f", "9.0f"),
            ("3 * (0.5f + 0.25f) / 2 - 0.125f", "1.0f"),
            ("(16777216.0f + 1.0f) - 16777216.0f", "0.0f"),
            ("(1 / 2) + 0.25f", "0.25f"),
            ("((float)(3 + 2)) * 0.5f", "2.5f"),
            ("((int)2.75f)", "2.0f"),
            ("(float)((int)(1.25f + 2.0f)) + 0.5f", "3.5f"),
            ("((int)1.75f + (int)2.5f) * 0.5f", "1.5f"),
            ("(float)((_Bool)0.25f)", "1.0f"),
            ("(float)sizeof(\"ab\")", "3.0f"),
            ("0.0f ? 1.0f : 2.5f", "2.5f"),
            ("(float)(uint16_t)65535.75f", "65535.0f"),
            ("(float)(int16_t)-32768.75f", "-32768.0f"),
            ("(float)(uint32_t)4000000000.0f", "4000000000.0f"),
            ("(float)(int8_t)-128.75f", "-128.0f"),
        )
        for expression, literal in cases:
            source = "#include <stdint.h>\nfloat probe = " + expression + ";\n"
            neighbor = "#include <stdint.h>\nfloat probe = " + literal + ";\n"
            with self.subTest(expression=expression):
                self.assertEqual(self.code(self.compile(source)),
                                 self.code(self.compile(neighbor)))

    def test_nested_float_constant_unary_matches_literal(self):
        for expression in ("-(-2.5f)", "+(-(-2.5f))"):
            source = "float out; void probe(void) { out = " + expression + "; }\n"
            neighbor = "float out; void probe(void) { out = 2.5f; }\n"
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(expression=expression, options=options):
                    self.assertEqual(self.code(self.compile(source, options)),
                                     self.code(self.compile(neighbor, options)))

    def test_float_constant_truth_matches_integer_literal(self):
        cases = (
            ("return !0.25f;", "return 0;"),
            ("return !(-0.0f);", "return 1;"),
            ("return !!0.25f;", "return 1;"),
            ("return 2.5f && 1;", "return 1;"),
            ("return (1.0f > 2.0f) || (1 == 1);", "return 1;"),
            ("if (2.3f) return 7; return 0;", "if (1) return 7; return 0;"),
            ("if (0.0f) return 7; return 0;", "if (0) return 7; return 0;"),
            ("while (1.0f) { break; } return 7;", "while (1) { break; } return 7;"),
        )
        for body, control in cases:
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(body=body, options=options):
                    source = "int probe(void) { " + body + " }\n"
                    neighbor = "int probe(void) { " + control + " }\n"
                    self.assertEqual(self.code(self.compile(source, options)),
                                     self.code(self.compile(neighbor, options)))
    def test_integer_compound_lvalues_match_expanded_assignment(self):
        cases = (
            ("struct S { unsigned char b[4]; } s;", "s.b[2]", "^", "1"),
            ("long value; float rhs;", "value", "*", "rhs"),
        )
        for declarations, target, operator, rhs in cases:
            compound = (declarations + " void probe(void) { " + target + " " +
                        operator + "= " + rhs + "; }\n")
            expanded = (declarations + " void probe(void) { " + target + " = " +
                        target + " " + operator + " " + rhs + "; }\n")
            release = self.code(self.compile(compound))
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(target=target, operator=operator, options=options):
                    actual = self.code(self.compile(compound, options))
                    self.assertEqual(actual, self.code(self.compile(expanded, options)))
                    if options == ("-gline",):
                        self.assertEqual(actual, release)

    def test_byte_compound_shifts_match_promoted_assignment(self):
        cases = (
            ("unsigned char initial, count;", "unsigned char",
             "unsigned char x = initial;", "<<"),
            ("signed char x; unsigned int count;", "int", "", ">>"),
        )
        for declarations, result_type, initializer, operator in cases:
            template = (declarations + " " + result_type + " probe(void) { " +
                        initializer + " %s; return x; }\n")
            compound = template % ("x " + operator + "= count")
            expanded = template % ("x = x " + operator + " count")
            release = self.code(self.compile(compound))
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(operator=operator, options=options):
                    actual = self.code(self.compile(compound, options))
                    self.assertEqual(actual, self.code(self.compile(expanded, options)))
                    if options == ("-gline",):
                        self.assertEqual(actual, release)

    @unittest.skipUnless((ROOT / "m80c").is_file() and (ROOT / "dccpeep").is_file(),
                         "built assembler and peephole optimizer required")
    def test_block_word_widening_is_no_larger_than_same_signed_control_after_peep(self):
        for target, parameter in (("int16_t", "uint16_t"),
                                  ("uint16_t", "int16_t")):
            source = ("#include <stdint.h>\nint32_t g, a[2]; "
                      "void probe(" + parameter + " x) { { " + target +
                      " b = x; g = b; a[1] = b; } }\n")
            control = source.replace(parameter + " x", target + " x")
            with self.subTest(target=target):
                actual = self.machine_sizes(source)
                expected = self.machine_sizes(control)
                # Peephole forwarding can eliminate the local's reloads,
                # making this smaller than the parameter-only control.
                self.assertLessEqual(actual["PEEP"], expected["PEEP"])
                self.assertLessEqual(actual["RAW"], expected["RAW"] + 12)
                for stack in ((), ("-fstack-check",)):
                    self.assertEqual(self.code(self.compile(source, stack)),
                                     self.code(self.compile(source, stack + ("-gline",))))

    def test_float_conversion_retains_cast_signedness(self):
        cases = (
            ("long x", "(unsigned long)x", "__fulf"),
            ("unsigned long x", "(long)x", "__flf"),
            ("signed char x", "(long)(unsigned long)x", "__flf"),
            ("int x", "(long)(unsigned long)x", "__flf"),
        )
        for parameter, expression, helper in cases:
            source = ("float out; void probe(" + parameter + ") { out = " +
                      expression + "; }\n")
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(parameter=parameter, expression=expression,
                                  options=options):
                    assembly = self.compile(source, options)
                    self.assertIn("call " + helper, assembly)
                    other = "__flf" if helper == "__fulf" else "__fulf"
                    self.assertNotIn("call " + other, assembly)
        cast = "long probe(long x) { return (unsigned long)x; }\n"
        control = "long probe(long x) { return x; }\n"
        self.assertEqual(self.code(self.compile(cast)),
                         self.code(self.compile(control)))

    def test_wide_incdec_matches_typed_compound_update(self):
        for value_type in ("long", "unsigned long", "float"):
            unit = "1.0f" if value_type == "float" else "1"
            for update, compound in (("++", "+="), ("--", "-=")):
                for prefix in (False, True):
                    operation = update + "p[1]" if prefix else "p[1]" + update
                    source = "void probe(" + value_type + " *p) { "
                    control = source + "p[1] " + compound + " " + unit + "; }\n"
                    source += operation + "; }\n"
                    for options in ((), ("-fstack-check",), ("-gline",)):
                        with self.subTest(value_type=value_type, update=update,
                                          prefix=prefix, options=options):
                            self.assertEqual(self.code(self.compile(source, options)),
                                             self.code(self.compile(control, options)))

    def test_narrowed_long_postfix_matches_direct_assignment(self):
        for value_type in ("long", "unsigned long"):
            for update in ("++", "--"):
                body = value_type + " value; int probe(void) { "
                control = body + "int old; old = value" + update + "; return old; }\n"
                for result in ("(int)(value" + update + ")", "value" + update):
                    source = body + "return " + result + "; }\n"
                    for options in ((), ("-fstack-check",), ("-gline",)):
                        with self.subTest(value_type=value_type, result=result,
                                          options=options):
                            self.assertEqual(self.code(self.compile(source, options)),
                                             self.code(self.compile(control, options)))

    def test_deferred_float_incdec_uses_float_unit(self):
        for operation, compound, helper in (("p[0]++", "+=", "__faf"),
                                             ("--p[0]", "-=", "__fsf")):
            body = "void probe(void) { { float p[2] = {2.5f, 0.0f}; "
            tail = " out = p[0]; } }\n"
            source = "float out; " + body + operation + ";" + tail
            control = "float out; " + body + "p[0] " + compound + " 1.0f;" + tail
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(operation=operation, options=options):
                    assembly = self.compile(source, options)
                    self.assertIn("call " + helper, assembly)
                    self.assertEqual(self.code(assembly),
                                     self.code(self.compile(control, options)))

    def test_little_endian_writers_combine(self):
        for value_type in ("unsigned int", "int"):
            for body in (
                "p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);",
                "p[0] = v & 255; p[1] = (v >> 8) & 255;",
            ):
                source = "void probe(char *p, " + value_type + " v) { " + body + " }\n"
                for options in ((), ("-fstack-check",), ("-gline",)):
                    with self.subTest(value_type=value_type, body=body, options=options):
                        with mock.patch.dict(ENV, {"DCC_MIR_CSE_REPORT": "1"}):
                            assembly, report = self.compile_report(source, options)
                        self.assertIn("little-endian-store function=probe combined=1", report)
                        self.assertNotRegex(assembly, r"\bsbc a,a\b|\bsrl h\b")
                        self.assertRegex(assembly, r"\bld \(hl\),e\n\s*inc hl\n\s*ld \(hl\),d")

    def test_little_endian_writer_near_misses(self):
        bodies = (
            "p[0] = v; p[2] = v >> 8;",
            "p[0] = v; q[1] = v >> 8;",
            "p[0] = v; p[1] = v >> 7;",
            "p[0] = v; p[1] = v >> 9;",
            "p[1] = v; p[0] = v >> 8;",
            "p[0] = v; p[1] = other >> 8;",
            "p[0] = v; p[1] = (_Bool)(v >> 8);",
            "p[0] = (_Bool)v; p[1] = v >> 8;",
            "p[0] = v; observe(p); p[1] = v >> 8;",
            "p[0] = v; other = p[0]; p[1] = v >> 8;",
            "p[0] = v; *q = 23; p[1] = v >> 8;",
            "p[0] = v; if (other) p[1] = v >> 8;",
        )
        for body in bodies:
            with self.subTest(body=body):
                source = ("extern void observe(char *);\n"
                          "void probe(char *p, char *q, unsigned int v) {\n"
                          " volatile int other = 17;\n" + body + "\n}\n")
                with mock.patch.dict(ENV, {"DCC_MIR_CSE_REPORT": "1"}):
                    _, report = self.compile_report(source)
                self.assertNotIn("little-endian-store function=probe", report)
        for qualifier in ("volatile char *p", "volatile char **p"):
            with self.subTest(qualifier=qualifier):
                access = "p" if "**" not in qualifier else "(*p)"
                source = ("void probe(" + qualifier + ", unsigned int v) { " +
                          access + "[0] = v; " + access + "[1] = v >> 8; }\n")
                with mock.patch.dict(ENV, {"DCC_MIR_CSE_REPORT": "1"}):
                    _, report = self.compile_report(source)
                self.assertNotIn("little-endian-store function=probe", report)

    def machine_sizes(self, source):
        assembly = self.compile(source)
        sizes = {}
        with tempfile.TemporaryDirectory(prefix="dcc-writer-size-") as directory:
            path = Path(directory)
            (path / "RAW.MAC").write_text(assembly, encoding="ascii")
            result = subprocess.run(
                [str(ROOT / "dccpeep"), "RAW.MAC", "PEEP.MAC"], cwd=path,
                capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            for name in ("RAW", "PEEP"):
                with self.subTest(pipeline=name):
                    result = subprocess.run(
                        [str(ROOT / "m80c"), "=" + name + ".MAC",
                         "/X", "/O", "/Z", "/L"], cwd=path,
                        capture_output=True, text=True, timeout=30)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    listing = (path / (name + ".PRN")).read_text()
                    end = re.search(
                        r"^([0-9A-F]+)\s+\d+\s+;@dcc.lto end _probe$",
                        listing, re.MULTILINE)
                    self.assertIsNotNone(end, listing)
                    sizes[name] = int(end.group(1), 16)
        return sizes

    @unittest.skipUnless((ROOT / "m80c").is_file() and (ROOT / "dccpeep").is_file(),
                         "built assembler and peephole optimizer required")
    def test_little_endian_writer_machine_size(self):
        source = ("void probe(char *p, unsigned int v) {\n"
                  " p[0] = (unsigned char)v;\n"
                  " p[1] = (unsigned char)(v >> 8);\n}\n")
        for pipeline, size in self.machine_sizes(source).items():
            self.assertLessEqual(size, {"RAW": 25, "PEEP": 20}[pipeline])

    @unittest.skipUnless((ROOT / "m80c").is_file() and (ROOT / "dccpeep").is_file(),
                         "built assembler and peephole optimizer required")
    def test_bit_window_copy_and_decimal_machine_sizes(self):
        probes = (
            ("unsigned int probe(unsigned int v) { return (v >> 7) & 255; }",
             {"RAW": 18, "PEEP": 16}),
            ('#include "string.h"\n'
             "char *probe(char *d, const char *s, unsigned int n) {"
             " memcpy(d,s,n); return d+n; }",
             {"RAW": 39, "PEEP": 39}),
            ("void probe(char *dest, int value, int width) { int i;"
             " if(value<0) value=0;"
             " for(i=width-1;i>=0;--i) {"
             " dest[i]='0'+value%10; value=value/10; } dest[width]=0; }",
             {"RAW": 177, "PEEP": 154}),
        )
        for source, maximum in probes:
            for pipeline, size in self.machine_sizes(source).items():
                with self.subTest(source=source, pipeline=pipeline):
                    self.assertLessEqual(size, maximum[pipeline])

    @staticmethod
    def code(assembly):
        return "\n".join(line.split(";", 1)[0].strip()
                         for line in assembly.splitlines()
                         if line.split(";", 1)[0].strip())

    def promotion_code(self, assembly):
        code = self.code(assembly)
        # Promotion-equivalent expressions can take different forwarding paths.
        # An adjacent push/pop changes neither HL nor flags. At a signed-long
        # extension, flags from the word arithmetic are overwritten by rlca;
        # add -N and subtract N therefore have the same observable result.
        code = code.replace("push hl\npop hl\n", "")
        return re.sub(
            r"ld de,(\d+)\nadd hl,de(?=\nld a,h\nrlca\nsbc a,a)",
            lambda match: "ld de,%d\nor a\nsbc hl,de" %
            ((-int(match.group(1))) & 0xffff), code)

    def test_bitfield_promotions_match_explicit_signed_operands(self):
        prefix = ("struct S { unsigned int small:11; unsigned int full:16; "
                  "int signed_field:11; unsigned int ordinary; } s; int sel; ")
        cases = (
            ("-s.small", "-(int)s.small"),
            ("~s.small", "~(int)s.small"),
            ("+(s.small + 1) - 1000", "+((int)s.small + 1) - 1000"),
            ("(s.small / 2) - 1000", "((int)s.small / 2) - 1000"),
            ("(s.small >> 1) - 1000", "((int)s.small >> 1) - 1000"),
            ("1 - (sel ? s.small : 1)", "1 - (sel ? (int)s.small : 1)"),
            ("(sel ? -1000 : s.small) > 1", "(sel ? -1000 : (int)s.small) > 1"),
            ("-s.full", "-(unsigned int)s.full"),
            ("-s.ordinary", "-(unsigned int)s.ordinary"),
            ("-s.signed_field", "-(int)s.signed_field"),
        )
        for actual, control in cases:
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(expression=actual, options=options):
                    def compile_expression(expression):
                        return self.promotion_code(self.compile(
                            prefix + "long probe(void) { return " + expression + "; }",
                            options))
                    self.assertEqual(compile_expression(actual),
                                     compile_expression(control))

    def test_bitfield_promotions_survive_scoped_type_repair(self):
        prefix = ("struct S { unsigned int a:1; unsigned int b:6; } s; "
                  "int sign; long out; ")
        cases = (
            ("-s.b", "-(int)s.b"),
            ("~s.b", "~(int)s.b"),
            ("(s.b + 1) - 1000", "((int)s.b + 1) - 1000"),
            ("-3 > sign * (b + s.a)", "-3 > sign * (b + (int)s.a)"),
            ("(b ? s.b : b) - 1000", "(b ? (int)s.b : b) - 1000"),
            ("(b ? (unsigned int)s.b : b) > -1",
             "(b ? (unsigned int)(int)s.b : b) > -1"),
        )
        for actual, control in cases:
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(expression=actual, options=options):
                    def compile_expression(expression):
                        return self.promotion_code(self.compile(
                            prefix + "void probe(void) { { unsigned char b = 0; "
                            "out = " + expression + "; } }", options))
                    self.assertEqual(compile_expression(actual),
                                     compile_expression(control))

    def test_constant_trees_match_literal_returns(self):
        cases = (
            ("unsigned int", "(65535U - 24) / (15 + 2)", "3853U"),
            ("int", "(int)65535U / 2", "0"),
            ("int", "(int)65529U % 3", "-1"),
            ("int", "((int)65535U >> 7) + 2", "1"),
            ("int", "(int)65535U < 0", "1"),
            ("int", "!((unsigned long)(unsigned int)32768UL * 2UL)", "0"),
            ("int", "(_Bool)((unsigned long)(unsigned int)32768UL * 2UL)", "1"),
            ("long", "(-80000L / 7L) + (-80000L % 7L)", "-11432L"),
            ("unsigned long", "((4294967295UL - 24UL) / 17UL)",
             "252645133UL"),
            ("unsigned long", "(65535UL * 65535UL) ^ 0xffUL",
             "4294836478UL"),
            ("unsigned int", "((unsigned int)32768UL + 32768U) | 3", "3U"),
        )
        for options in ((), ("-fstack-check",), ("-gline",)):
            for return_type, expression, expected in cases:
                with self.subTest(expression=expression, options=options):
                    template = return_type + " probe(void) { return %s; }\n"
                    actual = self.compile(template % expression, options)
                    literal = self.compile(template % expected, options)
                    self.assertEqual(self.code(actual), self.code(literal))

    def test_invalid_constant_operations_are_not_folded(self):
        for expression, helper in (("(65535U - 24) / zero", "__divu"),
                                   ("(65535U - 24) % zero", "__modu")):
            with self.subTest(expression=expression):
                assembly = self.compile(
                    "unsigned int probe(void) { unsigned int zero = 0; return " +
                    expression + "; }\n")
                self.assertIn("call " + helper, assembly)

    def test_masked_shift_uses_only_the_low_word(self):
        for signedness in ("long", "unsigned long"):
            source = (
                "unsigned int probe(" + signedness + " position, int identity) {\n"
                " return ((unsigned int)(position >> 7) + identity * 3) & 15;\n"
                "}\n"
            )
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(signedness=signedness, options=options):
                    assembly = self.compile(source, options)
                    self.assertNotRegex(assembly, r"\bsra d\b|\bsrl d\b|\brr e\b")
                    self.assertRegex(assembly, r"\badd hl,hl\n\s*ld l,h\n\s*ld h,0")
                    self.assertNotRegex(assembly, r"\bcall __[lr][gs]s\b")

    def test_shift_keeps_upper_bits_when_they_are_observable(self):
        bodies = (
            "return (unsigned int)(position >> 7);",
            "return (unsigned int)(position >> 7) & 1023;",
            "unsigned int saved = (unsigned int)(position >> 7); return saved;",
            "return ((unsigned int)(position >> 16) + identity) & 15;",
            "return ((unsigned int)(position >> identity) + identity) & 15;",
            "return !!(unsigned int)(position >> 7);",
        )
        for body in bodies:
            with self.subTest(body=body):
                assembly = self.compile(
                    "unsigned int probe(long position, int identity) { " +
                    body + " }\n")
                self.assertNotEqual(
                    len(re.findall(r"\bsra d\b|\bcall __lgs\b|\bld l,e\b",
                                   assembly)), 0, assembly)

    def test_demand_proof_is_bounded(self):
        source = (
            "unsigned int probe(long position, int identity) { return (" +
            "(unsigned int)(position >> 7)" + " + identity" * 80 +
            ") & 15; }\n"
        )
        assembly = self.compile(source)
        self.assertRegex(assembly, r"\bsra d\b|\bcall __lgs\b")

    def test_word_bit_windows_and_full_width_controls(self):
        for signedness in ("int", "unsigned int"):
            for count in range(4, 8):
                with self.subTest(signedness=signedness, count=count):
                    template = ("unsigned int probe(" + signedness +
                                " v) { return (v >> " + str(count) + ") %s; }\n")
                    narrowed = self.compile(template % "& 255")
                    self.assertRegex(narrowed, r"\bld l,h\n\s*ld h,0")
                    self.assertNotRegex(narrowed, r"\bsr[al] h\b")
                    complete = self.compile(template % "")
                    self.assertRegex(complete, r"\bsr[al] h\b")
        for suffix in ("& 511", "+ 1", "!= 0"):
            with self.subTest(suffix=suffix):
                assembly = self.compile(
                    "unsigned int probe(unsigned int v) { return (v >> 7) " +
                    suffix + "; }\n")
                self.assertRegex(assembly, r"\bsrl h\b")

    def test_byte_crossing_word_shifts(self):
        for count in range(8, 16):
            for value_type, operator in (("unsigned int", "<<"),
                                         ("unsigned int", ">>"), ("int", ">>")):
                source = (f"{value_type} probe({value_type} v) {{"
                          f" return v {operator} {count}; }}\n")
                for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                    with self.subTest(count=count, value_type=value_type,
                                      operator=operator, options=options):
                        assembly = self.compile(source, options)
                        self.assertNotRegex(assembly, r"\b(?:srl h|sra h|rr l|add hl,hl)\b")
                        if operator == ">>":
                            self.assertRegex(assembly, r"\bld l,(?:h|a)\b")
                            if value_type == "unsigned int" and count >= 12:
                                self.assertIn(f"and {255 >> (count - 8)}", assembly)
                                self.assertEqual(assembly.count("rlca"), 16 - count)
                            elif value_type == "int" and count == 15:
                                self.assertIn("sbc a,a", assembly)
                                self.assertNotRegex(assembly, r"\bsra [al]\b")
                            else:
                                shift = "srl l" if value_type == "unsigned int" else r"sra [al]"
                                self.assertEqual(len(re.findall(shift, assembly)), count - 8)
                        elif count == 8:
                            self.assertRegex(assembly, r"\bld h,(?:l|a)\b")
                        else:
                            self.assertIn("ld h,a", assembly)
                            self.assertEqual(assembly.count("add a,a"), count - 8)
        variable = self.compile(
            "unsigned int probe(unsigned int v, int n) { return v >> n; }\n")
        self.assertRegex(variable, r"\bsrl h\n\s*rr l\b")
        self.assertIn("djnz", variable)

    @unittest.skipUnless((ROOT / "m80c").is_file() and (ROOT / "dccpeep").is_file(),
                         "built assembler and peephole optimizer required")
    def test_byte_crossing_word_shift_machine_sizes(self):
        for count in range(8, 16):
            for value_type, operator, maximum in (
                    ("unsigned int", "<<", 9 + count - 8),
                    ("unsigned int", ">>",
                     9 + 2 * (count - 8) if count < 12 else 12 + 16 - count),
                    ("int", ">>", 10 + 2 * (count - 8) if count < 15 else 10)):
                source = (f"{value_type} probe({value_type} v) {{"
                          f" return v {operator} {count}; }}")
                for pipeline, size in self.machine_sizes(source).items():
                    with self.subTest(count=count, value_type=value_type,
                                      operator=operator, pipeline=pipeline):
                        self.assertLessEqual(size, maximum)

    def test_memcpy_end_pointer_and_near_misses(self):
        header = '#include "string.h"\n'
        positive = (
            "char *probe(char *d, const char *s, unsigned int n) {"
            " memcpy(d,s,n); d += n; return d; }\n")
        for options in ((), ("-fstack-check",), ("-gline",)):
            with self.subTest(options=options):
                assembly = self.compile(header + positive, options)
                self.assertRegex(assembly, r"\bcall __mcf\n\s*ex de,hl")
                tail = assembly.split("call __mcf", 1)[1]
                self.assertNotIn("add hl,de", tail)
        negatives = (
            "char *probe(char *d, const char *s, unsigned int n) {"
            " char *r=memcpy(d,s,n); d+=n; return r; }",
            "int *probe(int *d, const char *s, unsigned int n) {"
            " memcpy(d,s,n); d+=n; return d; }",
            "char *probe(char *d, const char *s, unsigned int n) {"
            " memcpy(d,s,n); d+=n+1; return d; }",
            "char *probe(char *d, const char *s, unsigned int *n) {"
            " memcpy(d,s,*n); d+=*n; return d; }",
            "char *probe(char *d, const char *s, volatile unsigned int n) {"
            " memcpy(d,s,n); d+=n; return d; }",
        )
        for body in negatives:
            with self.subTest(body=body):
                self.assertNotRegex(self.compile(header + body),
                                    r"\bcall __mcf\n\s*ex de,hl")

    def test_word_divmod_fusion_stays_in_one_block(self):
        for typename, helper in (("int", "__sdivmod"),
                                 ("unsigned int", "__udivmod")):
            for first, second in (("/", "%"), ("%", "/")):
                for options in ((), ("-fstack-check",), ("-gline",)):
                    with self.subTest(typename=typename, first=first,
                                      options=options):
                        signature = (f"{typename} probe(int op, {typename} x, "
                                     f"{typename} y) {{ {typename} r;")
                        body = (f"switch(op) {{ case 0: r=x{first}y; break;"
                                f" case 1: r=x{second}y; break;"
                                " default: r=0; break; } return r; }")
                        assembly = self.compile(signature + body, options)
                        self.assertNotIn("call " + helper, assembly)
                        # The same operands within one block still fuse.
                        body = (f"{typename} s; r=x{first}y; s=x{second}y;"
                                " return r+s; }")
                        assembly = self.compile(signature + body, options)
                        self.assertEqual(assembly.count("call " + helper), 1)

    def test_remainder_first_decimal_fusion(self):
        source = (
            "void probe(char *dest, int value, int width) { int i;"
            " if(value<0) value=0;"
            " for(i=width-1;i>=0;--i) {"
            " dest[i]='0'+value%10; value=value/10; } dest[width]=0; }\n")
        for options in ((), ("-fstack-check",), ("-gline",)):
            with self.subTest(options=options):
                assembly = self.compile(source, options)
                self.assertEqual(assembly.count("call __sdivmod"), 1)
                self.assertNotRegex(assembly, r"\bcall __(?:divs|mods)\b")
        for body in (
            "int r=*v%10; *p=r; return *v/10;",
            "int r=v%10; v=17; *p=r; return v/10;",
            "int r=v%10; observe(&v); *p=r; return v/10;",
        ):
            with self.subTest(body=body):
                parameter = "int *v" if "*v" in body else "int v"
                assembly = self.compile(
                    "extern void observe(int *);\n"
                    "int probe(char *p, " + parameter + ") {" + body + "}\n")
                self.assertNotIn("call __sdivmod", assembly)
        assembly = self.compile(
            "int probe(char *p, volatile int v) {"
            " int r=v%10; *p=r; return v/10; }\n")
        self.assertNotIn("call __sdivmod", assembly)

    def test_byte_only_cast_does_not_extend_but_word_use_does(self):
        source = "void probe(char *p, int v) { *p=(char)(v+48); }\n"
        for options in ((), ("-fstack-check",), ("-gline",)):
            with self.subTest(options=options):
                self.assertNotIn("sbc a,a", self.compile(source, options))
        for result in ("(char)v", "(_Bool)v", "(int)(char)v"):
            with self.subTest(result=result):
                assembly = self.compile(
                    "int probe(int v) { return " + result + "; }\n")
                self.assertRegex(assembly, r"\bsbc a,a\b|\bor l\b")
        for value_type in ("char", "unsigned char"):
            for options in ((), ("-fstack-check",), ("-gline",)):
                with self.subTest(value_type=value_type, options=options):
                    assembly = self.compile(
                        "void probe(char *p, " + value_type +
                        " v) { *p=v; }\n", options)
                    self.assertNotIn("sbc a,a", assembly)
            if value_type == "char":
                assembly = self.compile("int probe(char v) { return v; }\n")
                self.assertIn("sbc a,a", assembly)

    def test_interleaved_byte_phi_keeps_incoming_parameter_live(self):
        for byte_type, expression in (
            ("signed char", "(int)l - x"),
            ("unsigned char", "(int)l + x"),
            ("signed char", "-l - x"),
        ):
            source = ("int sel; unsigned int probe(unsigned int x) { " +
                      byte_type + " l = 0; "
                      "if (sel) x = 1; else l = 100; "
                      "return " + expression + "; }\n")
            release = self.code(self.compile(source))
            for options in ((), ("-fstack-check",), ("-gline",), ("-g",)):
                with self.subTest(byte_type=byte_type, expression=expression,
                                  options=options), mock.patch.dict(
                                      ENV, DCC_MIR_REPORT="1",
                                      DCC_MIR_LIVENESS_VERIFY="1"):
                    assembly, report = self.compile_report(source, options)
                    # Full debug keeps these objects in memory, without PHIs.
                    if options != ("-g",):
                        self.assertRegex(
                            report, r"param\s+v0 = x .* live in=0 out=[1-9]")
                    if options == ("-gline",):
                        self.assertEqual(self.code(assembly), release)

    def test_line_debug_preserves_optimized_code(self):
        source = (
            "unsigned int probe(long position, int identity) {\n"
            " return (((unsigned int)(position >> 7) + identity * 3) & 15)\n"
            "        + (65535U - 24) / 17;\n"
            "}\n"
        )
        for options in ((), ("-fstack-check",)):
            with self.subTest(options=options):
                self.assertEqual(
                    self.code(self.compile(source, options)),
                    self.code(self.compile(source, (*options, "-gline"))))

    def test_volatile_fetch_still_reads_both_words(self):
        source = (
            "volatile long observed;\n"
            "unsigned int fetch(void) {\n"
            " return ((unsigned int)(observed >> 7) + 3) & 15;\n"
            "}\n"
        )
        assembly = self.compile(source)
        self.assertRegex(assembly, r"\bld (?:hl|de|bc|iy),\(_observed\)")
        self.assertRegex(assembly, r"\bld (?:hl|de|bc|iy),\(_observed\+2\)")

    @unittest.skipUnless(shutil.which("ntvcm"), "ntvcm required for target oracle")
    def test_target_integer_oracles_in_both_pipelines(self):
        source = r'''
#include "stdio.h"
#include "string.h"
struct PromotionBits { unsigned int small:11; } promotion_bits;
struct ScopedPromotionBits { unsigned int a:1; unsigned int b:6; } scoped_bits;
long implicit_promotion(void) { return +(promotion_bits.small + 1) - 1000; }
long explicit_promotion(void) { return +((int)promotion_bits.small + 1) - 1000; }
long scoped_implicit(void) {
    { unsigned char b=0; return (scoped_bits.b + 1) - 1000; }
}
long scoped_explicit(void) {
    { unsigned char b=0; return ((int)scoped_bits.b + 1) - 1000; }
}
int promotion_checks(void) {
    int v;
    for (v=0; v<2048; ++v) {
        long expected=(long)v + 1 - 1000;
        promotion_bits.small=v;
        if (implicit_promotion()!=expected || explicit_promotion()!=expected)
            return 1;
        if (v<64) {
            scoped_bits.b=v;
            if (scoped_implicit()!=expected || scoped_explicit()!=expected)
                return 2;
        }
    }
    return 0;
}
static float shadow_result;
static float shadow_call(void) { return 0.5f; }
int shadow_home_checks(void) {
    float value = 1000.0f;
    int n = 2;
    while (n > 0) {
        value = 5.0f;
        {
            float value = 65535.0f;
            {
                float value = shadow_call();
                shadow_result = value;
            }
            for (int i = 0; i < 1; ++i)
                shadow_result = ++value;
        }
        n = n - 1;
    }
    return shadow_result != 65536.0f;
}
unsigned int bucket(long position, int identity) {
    return ((unsigned int)(position >> 7) + identity * 3) & 15;
}
unsigned int unsigned_bucket(unsigned long position, int identity) {
    return (((unsigned int)(position >> 7) - identity) ^ 15) & 15;
}
unsigned int wide(long position) {
    return (unsigned int)(position >> 7) & 1023;
}
unsigned int truth(long position) {
    return !!(unsigned int)(position >> 7);
}
unsigned int window4(unsigned int v) { return (v >> 4) & 255; }
unsigned int window5(unsigned int v) { return (v >> 5) & 255; }
unsigned int window6(unsigned int v) { return (v >> 6) & 255; }
unsigned int window7(unsigned int v) { return (v >> 7) & 255; }
unsigned int signed_window4(int v) { return (v >> 4) & 255; }
unsigned int signed_window5(int v) { return (v >> 5) & 255; }
unsigned int signed_window6(int v) { return (v >> 6) & 255; }
unsigned int signed_window7(int v) { return (v >> 7) & 255; }
unsigned int xor_right9(unsigned int v) { return v ^ (v >> 9); }
unsigned int xor_left8(unsigned int v) { return v ^ (v << 8); }
void byte_store(char *p, char v) { *p=v; }
int byte_word(char v) { return v; }
int byte_shared(char *p, char v) { *p=v; return v; }
char *copy_end(char *d, const char *s, unsigned int n) {
    memcpy(d,s,n); d+=n; return d;
}
char *copy_alias(char *d, const char *s, unsigned int *n) {
    memcpy(d,s,*n); d+=*n; return d;
}
void decimal(char *dest, int value, int width) {
    int i;
    if (value < 0) value = 0;
    for (i=width-1; i>=0; --i) {
        dest[i]='0'+value%10;
        value=value/10;
    }
    dest[width]=0;
}
int signed_parts(char *p, int value) {
    *p=value%10;
    value=value/10;
    return value;
}
int alias_parts(char *p, int *value) {
    *p=*value%10;
    return *value/10;
}
int value_checks(void) {
    static char source[260], dest[260];
    static int numbers[] = {-32768,-1,0,9,10,99,100,32767};
    static char *digits[] = {"00000","00000","00000","00009",
                            "00010","00099","00100","32767"};
    static unsigned int counts[] = {0,1,7,128,255};
    union Block { unsigned int n; char bytes[16]; } block;
    unsigned int v, n;
    int i, q;
    char text[6], remainder;
    for (i=0;i<260;++i) source[i]=(char)i;
    for (i=0;i<5;++i) {
        n=counts[i];
        dest[n]=73;
        if (copy_end(dest,source,n)!=dest+n ||
            memcmp(dest,source,n) || dest[n]!=73)
            return 1;
    }
    block.n=1; source[0]=7;
    if (copy_alias(block.bytes,source,&block.n)!=block.bytes+7 ||
        block.n!=7)
        return 2;
    block.n=123;
    if (alias_parts(block.bytes,(int *)&block.n)!=0 || block.n!=3)
        return 3;
    for (i=0;i<8;++i) {
        decimal(text,numbers[i],5);
        if (strcmp(text,digits[i])) return 4;
        q=signed_parts(&remainder,numbers[i]);
        if ((long)q!=(long)numbers[i]/10L ||
            remainder!=(char)((long)numbers[i]%10L))
            return 5;
    }
    for (i=-128;i<=127;++i) {
        byte_store(&remainder,(char)i);
        if (remainder!=i || byte_word((char)i)!=i ||
            byte_shared(&remainder,(char)i)!=i || remainder!=i)
            return 8;
    }
    v=0;
    do {
        if (window4(v)!=((v/16U)&255U) ||
            signed_window4((int)v)!=((v/16U)&255U))
            return 6;
        if (window5(v)!=((v/32U)&255U) ||
            window6(v)!=((v/64U)&255U) ||
            window7(v)!=((v/128U)&255U) ||
            signed_window5((int)v)!=((v/32U)&255U) ||
            signed_window6((int)v)!=((v/64U)&255U) ||
            signed_window7((int)v)!=((v/128U)&255U))
            return 7;
        if (xor_right9(v)!=(unsigned int)((unsigned long)v ^ ((unsigned long)v >> 9)) ||
            xor_left8(v)!=(unsigned int)((unsigned long)v ^ ((unsigned long)v << 8)))
            return 9;
        ++v;
    } while (v);
    return 0;
}
void put16(char *p, unsigned int v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}
void put_signed(char *p, int v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}
void put_masked(char *p, unsigned int v) {
    p[0] = v & 255;
    p[1] = (v >> 8) & 255;
}
void aliasing(char *p, unsigned int *v) {
    p[0] = (unsigned char)*v;
    p[1] = (unsigned char)(*v >> 8);
}
int writer_checks(void) {
    static unsigned int values[] = {0, 1, 127, 128, 255, 256,
        0x7fff, 0x8000, 0xa581, 0xff00, 0xffff};
    unsigned char bytes[4];
    unsigned int words[2];
    unsigned int v;
    int i, writer;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        v = values[i];
        for (writer = 0; writer < 3; ++writer) {
            bytes[0] = 0x35; bytes[3] = 0xca;
            if (writer == 0) put16((char *)bytes + 1, v);
            else if (writer == 1) put_signed((char *)bytes + 1, (int)v);
            else put_masked((char *)bytes + 1, v);
            if (bytes[0] != 0x35 || bytes[3] != 0xca ||
                bytes[1] != (v & 255) || bytes[2] != v / 256U)
                return 1;
        }
    }
    words[0] = 0xa581; words[1] = 0xce42;
    aliasing((char *)words + 1, words);
    if (words[0] != 0x8181 || words[1] != 0xce81)
        return 2;
    return 0;
}
volatile long observed;
volatile long shared_observation;
struct Flags { char pad[3]; unsigned char first; char gap; unsigned char second; };
volatile struct Flags flags;
void set_flag(int condition) {
    if (condition)
        flags.first = 0;
    else
        flags.second = 193;
}
unsigned int fetch(void) {
    return ((unsigned int)(observed >> 7) + 3) & 15;
}
unsigned int shared(long position) {
    long shifted = position >> 7;
    shared_observation = shifted;
    return (unsigned int)shifted & 15;
}
struct Cell { char prefix; int value; long tail; };
static struct Cell cells[] = {{1, 101, 1001L}, {2, 202, 2002L}, {3, 303, 3003L}};
typedef char Row[5];
typedef Row Pair[2];
static const Pair rows[] = {{"1", "12"}, {"123", "1234"}};
int addresses(void) {
    int failures = 0;
    long *tail = &cells[2].tail;
    if (*tail != 3003L)
        ++failures;
    *tail = 3333L;
    if (cells[1].value != 202 || cells[2].tail != 3333L)
        ++failures;
    if (rows[0][0][0] != '1' || rows[0][0][1] != 0 ||
        rows[1][1][3] != '4' || rows[1][1][4] != 0)
        ++failures;
    return failures;
}
int main(void) {
    static long values[] = {0L, 1L, 127L, 128L, 2047L, 2048L,
        32767L, 32768L, 65535L, 65536L, 8388608L, 2147483647L,
        -1L, -128L, -129L, -32768L, -65536L, -2147483647L - 1L};
    int i, j;
    unsigned long bits;
    unsigned int quotient;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        bits = (unsigned long)values[i];
        quotient = (unsigned int)(bits / 128UL);
        for (j = -3; j < 4; ++j)
            if (bucket(values[i], j) != ((quotient + j * 3) & 15) ||
                unsigned_bucket(bits, j) != (((quotient - j) ^ 15) & 15))
                return 1;
        if (wide(values[i]) != (quotient & 1023) ||
            truth(values[i]) != (quotient != 0))
            return 2;
        observed = values[i];
        if (fetch() != ((quotient + 3) & 15))
            return 3;
        if (shared(values[i]) != (quotient & 15) ||
            shared_observation != values[i] >> 7)
            return 5;
    }
    if ((65535U - 24) / (15 + 2) != 3853U ||
        (int)65535U / 2 != 0 || (int)65529U % 3 != -1 ||
        -80000L / 7L != -11428L || -80000L % 7L != -4L)
        return 4;
    if (promotion_checks())
        return 13;
    if (shadow_home_checks())
        return 14;
    if (addresses())
        return 6;
    if (writer_checks())
        return 10;
    if (crossing_checks())
        return 12;
    i=value_checks();
    if (i) {
        printf("FAIL value check %d\n",i);
        return 11;
    }
    flags.first = 17;
    flags.second = 29;
    set_flag(1);
    if (flags.first != 0 || flags.second != 29)
        return 8;
    set_flag(0);
    if (flags.first != 0 || flags.second != 193)
        return 9;
    if (!((unsigned long)(unsigned int)32768UL * 2UL))
        return 7;
    puts("PASS integer optimizations");
    return 0;
}
'''
        crossing = []
        checks = []
        for count in range(8, 16):
            for name, value_type, wide_type, operator in (
                    ("left", "unsigned int", "unsigned long", "<<"),
                    ("right", "unsigned int", "unsigned long", ">>"),
                    ("signed", "int", "long", ">>")):
                function = f"crossing_{name}{count}"
                crossing.append(
                    f"{value_type} {function}({value_type} v) {{"
                    f" return v {operator} {count}; }}")
                checks.append(
                    f"if ({function}(({value_type})v) != "
                    f"({value_type})(({wide_type})({value_type})v {operator} {count}))"
                    " return 1;")
        crossing.append(
            "int crossing_checks(void) {\n"
            " static unsigned int values[] = {0,1,127,128,255,256,257,"
            "32767,32768U,32769U,65534U,65535U};\n"
            " unsigned int v; int i;\n"
            " for (i=0;i<sizeof(values)/sizeof(values[0]);++i) {\n"
            " v=values[i];\n" + "\n".join(checks) + "\n} return 0;\n}")
        source = source.replace("int main(void) {",
                                "\n".join(crossing) + "\nint main(void) {")
        with tempfile.TemporaryDirectory(prefix="dcc-integer-run-") as directory:
            build_timeout = int(os.environ.get("DCC_TEST_BUILD_TIMEOUT", "120"))
            path = Path(directory)
            (path / "probe.c").write_text(source, encoding="ascii")
            tool_arguments = [f"{tool}-tool={ROOT / tool}" for tool in
                              ("dcc", "dccpeep", "dccrtlstrip", "m80c", "l80c")]
            release = {}
            for peep, debug in ((p, d) for p in ("true", "false")
                                for d in ("false", "lines", "true")):
                with self.subTest(peep=peep, debug=debug):
                    result = subprocess.run(
                        [str(ROOT / "dccmake"), "probe.c", "dcc-output=PROBE",
                         "dcc-peep=" + peep, "dcc-stack-check=true",
                         "dcc-debug=" + debug,
                         "dcc-stack-bytes=1024", "dcc-include-directory=" + str(ROOT),
                         "dcc-runtime=" + str(ROOT / "DCCRTL.MAC"),
                         "dcc-use-emulated-m80=false", "dcc-use-emulated-l80=false",
                         *tool_arguments],
                        cwd=path, env=ENV, capture_output=True, text=True,
                        timeout=build_timeout,
                    )
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    binary = (path / "build" / "PROBE.COM").read_bytes()
                    if debug == "false":
                        release[peep] = binary
                    elif debug == "lines":
                        self.assertEqual(binary, release[peep])
                    result = subprocess.run(
                        [shutil.which("ntvcm"), "-p", "-s:0",
                         str(path / "build" / "PROBE.COM")],
                        cwd=path, capture_output=True, timeout=30,
                    )
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn(b"PASS integer optimizations", result.stdout)

    def test_narrowing_declines_dependency_written_outside_window(self):
        # BUG-270: a wide value assigned before the array's declaration (or
        # to a static) flows into the array, so it must stay 16 bits wide.
        declined = {
            "same scope": "int f(void) { int e; e = 300; int a[10];"
                          " a[0] = e; a[1] = 7; return a[0] + a[1]; }",
            "inner block": "int f(void) { int e; e = 300; { int a[10];"
                           " a[0] = e; a[1] = 7; return a[0] + a[1]; } }",
            "expression": "int f(int n) { int e; e = n * 100;"
                          " if (n > 0) { int a[4]; a[0] = e; a[1] = 1;"
                          " return a[0] + a[1]; } return 0; }",
            "static": "int f(void) { static int e = 300; int a[10];"
                      " a[0] = e; a[1] = 7; return a[0] + a[1]; }",
            "later write": "int f(int n) { int e, i, r; r = 0; i = 0;"
                           " while (i < 3) { if (i > 0) { int a[8];"
                           " a[0] = e; a[1] = 7; r += a[0] + a[1]; }"
                           " e = 300 + n + i; i++; } return r; }",
        }
        for name, source in declined.items():
            for options in ((), ("-fstack-check",)):
                with self.subTest(name=name, options=options):
                    self.assertEqual(self.compile(source, options),
                                     self.compile(source, ("-fno-narrow",) + options))

    def test_narrowing_keeps_byte_proofs_outside_window(self):
        # The unsigned-byte dependency is bounded by its type, and a block
        # with its own counters has no outside dependency: both stay narrowed.
        kept = {
            "unsigned byte": "int f(int n) { unsigned char e; e = 200 + n;"
                             " { int a[8]; a[0] = e; a[1] = 7;"
                             " return a[0] + a[1]; } }",
            "block counter": "int f(int n) { int r; r = 0; { int i; int a[16];"
                             " for (i = 15; i > 0; --i) a[i] = i; a[0] = 0;"
                             " for (i = 0; i < 16; i++) r += a[i] ^ n; }"
                             " return r; }",
        }
        for name, source in kept.items():
            with self.subTest(name=name):
                self.assertNotEqual(self.compile(source),
                                    self.compile(source, ("-fno-narrow",)))


if __name__ == "__main__":
    unittest.main()
