"""Recorded kernel views (dcc_mir_kview.c, scripts/kview-gen.py); build dcc first."""
from pathlib import Path
import importlib.util
import os
import re
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
DCC = Path(os.environ.get("KVIEW_TEST_DCC", str(ROOT / "dcc")))  # e.g. an ASan+UBSan build of dcc
GEN = ROOT / "scripts" / "kview-gen.py"
DATA = ROOT / "src" / "dcc" / "dcc_mir_kview_data.inc"
DUMP_FIELDS = ("op dst src1 src2 type imm label phi1 phi2 succ0 succ1 succn obj msize mflags pvmask pq bwidth bshift "
               "bmask so itemp narrow dmcast wpart pdstride poscale dpd dot dit dct n bn").split()


def load_generator():
    spec = importlib.util.spec_from_file_location("kview_gen", GEN)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def hand_dump(function, insns, next_value=1, next_label=1, label_bound=0, site="machine"):
    """A dump with one block of the given insns (dicts over DUMP_FIELDS; the rest 0)."""
    lines = ["kview-dump 1", "function %s site %s call 0 insns %d next_value %d next_label %d label_bound %d "
             "digest %s" % (function, site, len(insns), next_value, next_label, label_bound, "0" * 32)]
    for number, insn in enumerate(insns):
        lines.append("i %d %s" % (number, " ".join("%s=%s" % (f, insn.get(f, "" if f in ("n", "bn") else "0"))
                                                   for f in DUMP_FIELDS)))
    return "\n".join(lines + ["end", ""])


def c_unquote(literal):
    """The bytes (as one character each) of a C string literal made of plain characters and \\ooo or \\x escapes."""
    return re.sub(r"\\([0-7]{3}|.)", lambda m: chr(int(m.group(1), 8)) if len(m.group(1)) == 3 else m.group(1),
                  literal[1:-1])

# tmalloch's main is still accepted without a view; changing its second
# instruction defeats that kernel through the diagnostic hook.
KERNEL_APP = "tphi"
MUTATION_APP = "tmalloch"
MUTATION = {"DCC_MIR_MACHINE_MUTATE_FUNCTION": "main", "DCC_MIR_MACHINE_MUTATE": "1:immediate:99"}

POINTERS = """struct pair { int a; int b; };

int sum(struct pair *p) { return p->a + p->b; }

int main(void)
{
    struct pair q;

    q.a = 1;
    q.b = 2;
    return sum(&q);
}
"""
UNRELATED = "struct u1 { char c; };\nstruct u2 { long l; };\nstruct u3 { int x; };\n"
BIGGER = POINTERS.replace("int b; };", "int b; int c; };")


class KernelViewTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(dir=str(ROOT / "build"))
        self.addCleanup(self.tmp.cleanup)
        self.work = Path(self.tmp.name)
        self.empty_table = self.work / "empty.kvt"
        self.empty_table.write_text("kview-table 1\n")

    def invoke(self, source, flags=(), **env):
        full = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
        full.update(env)
        full.setdefault("DCC_MIR_KVIEW_TABLE", str(self.empty_table))
        return subprocess.run([str(DCC), "-I", str(ROOT), *flags, str(source), "-o", str(self.work / "out.mac")],
                              cwd=str(self.work), env=full, text=True, capture_output=True, check=False, timeout=60)

    def dcc(self, source, flags=(), **env):
        done = self.invoke(source, flags, **env)
        self.assertEqual(done.returncode, 0, done.stderr)
        text = (self.work / "out.mac").read_text().split("\n", 1)[1]  # the first line names the build
        return text, done.stderr

    def app(self, **env):
        return self.dcc(ROOT / "tests" / (KERNEL_APP + ".c"), **env)

    def mutation_app(self, **env):
        return self.dcc(ROOT / "tests" / (MUTATION_APP + ".c"), **env)

    def digests(self, source, flags=()):
        (self.work / "t.c").write_text(source)
        dump = self.work / "t.dump"
        dump.unlink() if dump.exists() else None
        self.dcc(self.work / "t.c", flags, DCC_MIR_KVIEW_DUMP=str(dump))
        found = re.findall(r"^function (\S+) site machine call 0 .* digest ([0-9a-f]{32})$", dump.read_text(), re.M)
        return dict(found)

    def generate(self, parent, typed, *specs, expect=0):
        table = self.work / "gen.kvt"
        done = subprocess.run(["python3", str(GEN), "--table", str(table), "--inc", str(self.work / "gen.inc"),
                               "--parent", str(parent), "--typed", str(typed), *specs], text=True,
                              capture_output=True, check=False, timeout=60)
        self.assertEqual(done.returncode, expect, done.stderr)
        return table, done

    def mutated_record(self):
        """Restore tmalloch's exact kernel after a diagnostic mutation."""
        unmutated, _ = self.mutation_app(DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        mutated, _ = self.mutation_app(DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"), **MUTATION)
        table, _ = self.generate(self.work / "D.dump", self.work / "T.dump", "main")
        return table.read_text(), unmutated, mutated
    def with_table(self, text, app=KERNEL_APP, **env):
        path = self.work / "case.kvt"
        path.write_text(text)
        return self.invoke(ROOT / "tests" / (app + ".c"), DCC_MIR_KVIEW_TABLE=str(path), **env)

    def test_every_insn_member_is_in_the_field_table(self):
        header = (ROOT / "src/dcc/dcc_mir_internal.h").read_text()
        body = re.search(r"struct MirInsn \{(.*?)\n\};", header, re.S).group(1)
        members = set(re.findall(r"(\w+)(?:\[\w+\])?(?:, \w+(?:\[\w+\])?)*;", re.sub(r"/\*.*?\*/", "", body, flags=re.S)))
        table = set(re.findall(r'KVF\("\w+", (\w+)', (ROOT / "src/dcc/dcc_mir_kview.c").read_text()))
        self.assertEqual(members, table)

    def test_checked_in_data_is_canonical_and_populated(self):
        text = DATA.read_text()
        count = re.search(r"Generated by scripts/kview-gen\.py; do not edit by hand\. (\d+) records", text)
        self.assertIsNotNone(count)
        self.assertGreater(int(count.group(1)), 0)
        self.assertEqual(len(re.findall(r'^    \{ ".*MIR_KVIEW_', text, re.M)), int(count.group(1)))
        self.assertIn("    { NULL, 0, 0, 0, { 0, 0 }, 0, 0, NULL, 0, NULL, 0, NULL, 0, NULL, 0 }", text)

    def test_empty_table_changes_nothing_and_reports_no_record(self):
        for app in ("tpeepi", "catalan", "tpihexb"):
            with self.subTest(app=app):
                path = ROOT / "tests" / (app + ".c")
                plain, _ = self.dcc(path)
                reported, log = self.dcc(path, DCC_MIR_KVIEW_REPORT="1")
                self.assertEqual(plain, reported)
                self.assertNotIn("kview: fired", log)
                self.assertNotIn("kview: restored", log)
                self.assertRegex(log, r"kview: tried \w+ no record\n")

    def test_view_returns_a_defeated_kernel_with_identical_output(self):
        unmutated, _ = self.mutation_app()
        for name in ("D.dump", "T.dump"):
            self.assertFalse((self.work / name).exists())
        self.mutation_app(DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        mutated, _ = self.mutation_app(DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"), **MUTATION)
        self.assertNotEqual(mutated, unmutated)
        self.assertGreater(len(mutated), len(unmutated))
        table = self.work / "t.kvt"
        done = subprocess.run(["python3", str(GEN), "--table", str(table), "--parent", str(self.work / "D.dump"),
                               "--typed", str(self.work / "T.dump"), "main"], text=True,
                              capture_output=True, check=False, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        viewed, log = self.mutation_app(DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1", **MUTATION)
        self.assertEqual(viewed, unmutated)
        self.assertIn("kview: fired main record 0\n", log)
        self.assertIn("kview: restored main digest ok\n", log)
        _, log = self.mutation_app(DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1")
        self.assertNotIn("kview: fired", log)
        other, log = self.mutation_app(DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1",
                                       DCC_MIR_MACHINE_MUTATE_FUNCTION="main",
                                       DCC_MIR_MACHINE_MUTATE="1:immediate:98")
        self.assertNotEqual(other, unmutated)
        self.assertRegex(log, r"kview: tried main no record \(1 record\(s\) of this function do not match")

    def test_compiled_view_feeds_the_spilled_semantic_kernels(self):
        output = self.work / "compiled.mac"
        env = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
        env["DCC_MIR_KVIEW_REPORT"] = "1"
        done = subprocess.run([str(DCC), "-I", str(ROOT), str(ROOT / "tests" / "tpihexb.c"),
                               "-o", str(output)], cwd=str(self.work), env=env, text=True,
                              capture_output=True, check=False, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertRegex(done.stderr, r"kview: fired visit_indices record \d+")
        self.assertIn("kview: restored visit_indices digest ok", done.stderr)

    def test_every_declared_and_alias_member_is_in_a_digest_table(self):
        header = (ROOT / "src/dcc/dcc_mir_internal.h").read_text()
        body = re.search(r"struct MirFunction \{(.*?)\n\};", header, re.S).group(1)
        members = set(re.findall(r"\b((?:declared|alias)_\w+)", re.sub(r"/\*.*?\*/", "", body, flags=re.S)))
        source = (ROOT / "src/dcc/dcc_mir_kview.c").read_text()
        tables = set(re.findall(r"\bKV[CS]\(((?:declared|alias)_\w+),", source))
        # capacities are allocation sizes; alias_census exists only under DCC_BIND_STATS,
        # and alias_starts is spent by the alias rewrite, before any kernel runs
        self.assertEqual(members - {"declared_capacity", "alias_capacity", "alias_starts", "alias_census"}, tables)

    def test_one_record_serves_every_stack_check_and_line_option_but_not_every_format(self):
        # The kernels emit the check themselves, and the option only renames the printf that is called.
        printing = POINTERS.replace("    return sum(&q);", '    printf("%d\\n", sum(&q));\n    return 0;')
        printing = "#include <stdio.h>\n" + printing
        plain = self.digests(printing)
        for flags in (("-fstack-check", "-ffloatio", "-flongio"), ("-gline",)):
            with self.subTest(flags):
                self.assertEqual(plain, self.digests(printing, flags))
        # %x and %o need a call that installs their conversion, which a kernel written for %d does not make.
        for conversion in "xo":
            self.assertNotEqual(plain, self.digests(printing.replace("%d", "%" + conversion)))

    def test_generator_gives_the_dumped_name_in_both_renderings(self):
        name = "a b%c\xe9"  # a space, a percent sign and a byte of 128 or more
        gen = load_generator()
        d_dump, t_dump = self.work / "d.dump", self.work / "t.dump"
        d_dump.write_text(hand_dump("f", [dict(op="2", n=gen.escape(name))]))
        t_dump.write_text(hand_dump("f", [dict(op="2", n="x")]))
        table, _ = self.generate(d_dump, t_dump, "f")
        self.assertIn("ovr 0 n=a%20b%25c%E9\n", table.read_text())
        self.assertEqual(gen.unescape("a%20b%25c%E9"), name)
        literal = re.search(r'\{0,"n",0,("(?:[^"\\]|\\.)*")\}', (self.work / "gen.inc").read_text()).group(1)
        self.assertEqual(c_unquote(literal), name)
        # the loader accepts the generator's escapes
        done = self.with_table(table.read_text())
        self.assertEqual(done.returncode, 0, done.stderr)

    def test_loader_rejects_a_corrupt_table_cleanly(self):
        header = "kview-table 1\nrecord main machine 75 48 " + "0" * 32 + " 75 48\n"
        cases = {
            "percent, one digit, then the end of the text": header.replace("main", "main%4"),
            "percent without digits": header.replace("main", "main%"),
            "percent with a non-hex digit": header.replace("main", "main%zz"),
            "run bounds that would overflow": header + "src 2147483647 0 2\nend\n",
            "negative count": header + "src 0 0 -1\nend\n",
            "a line longer than the loader reads": header + "# " + "x" * 5000 + "\nend\n",
            "an unknown field": header + "ovr 0 nosuch=1\nend\n",
        }
        for label, text in cases.items():
            with self.subTest(label):
                done = self.with_table(text)
                self.assertNotEqual(done.returncode, 0)
                self.assertIn("invalid DCC_MIR_KVIEW_TABLE", done.stderr)

    def test_applier_rejects_inconsistent_runs_cleanly(self):
        text, _, _ = self.mutated_record()
        source = re.search(r"^src (.+)$", text, re.M).group(0)
        count = int(re.search(r"^record main machine \d+ \d+ \w{32} (\d+) ", text, re.M).group(1))
        half = count // 2
        cases = {
            "overlapping runs": "src 0 0 %d %d %d %d\n" % (half, half - 1, count - half + 1, count - half),
            "under-covered": "src 0 0 %d\n" % (count - 1),
            "over-covered": "src 0 0 %d\n" % (count + 5),
            "run beyond the lowered MIR": "src 0 5 %d\n" % count,
        }
        for label, runs in cases.items():
            with self.subTest(label):
                done = self.with_table(text.replace(source + "\n", runs), app=MUTATION_APP, **MUTATION)
                self.assertNotEqual(done.returncode, 0)
                self.assertIn("corrupt kernel view record", done.stderr)


    def test_machine_view_grows_far_beyond_current_capacity(self):
        text, _, mutated = self.mutated_record()
        match = re.search(r"^record main machine (\d+) (\d+) (\w{32}) (\d+) (\d+)$", text, re.M)
        d_count = int(match.group(4))
        extra = 4096
        header = match.group(0)
        grown = "%s %d %s" % (header.rsplit(" ", 2)[0], d_count + extra,
                             match.group(5))
        table = text.replace(header, grown).replace(
            "end\n", "src %d -1 %d\nend\n" % (d_count, extra))
        done = self.with_table(table, app=MUTATION_APP,
                               DCC_MIR_KVIEW_REPORT="1", **MUTATION)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("kview: fired main record 0\n", done.stderr)
        self.assertIn("kview: restored main digest ok\n", done.stderr)
        self.assertEqual((self.work / "out.mac").read_text().split("\n", 1)[1], mutated)

    def test_spilled_view_larger_than_lowered_mir_is_accepted(self):
        source = ROOT / "tests" / "tpihexb.c"
        expected, _ = self.dcc(source)
        self.dcc(source, DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        self.dcc(source, DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"))
        table, _ = self.generate(self.work / "D.dump", self.work / "T.dump",
                                 "visit_indices:spilled@0:1")
        text = table.read_text()
        match = re.search(r"^record visit_indices spilled (\d+) (\d+) (\w{32}) (\d+) (\d+)$", text, re.M)
        d_count = int(match.group(4))
        header = match.group(0)
        grown = "%s %d %s" % (header.rsplit(" ", 2)[0], d_count + 1,
                             match.group(5))
        table = self.work / "spilled-large.kvt"
        table.write_text(text.replace(header, grown).replace(
            "end\n", "src %d -1 1\nend\n" % d_count))
        viewed, log = self.dcc(source, DCC_MIR_KVIEW_TABLE=str(table),
                               DCC_MIR_KVIEW_REPORT="1")
        self.assertEqual(viewed, expected)
        self.assertNotIn("exceeds lowered MIR", log)
        self.assertIn("kview: restored visit_indices digest ok\n", log)

    def test_machine_view_refuses_invalid_growth(self):
        text, expected, mutated = self.mutated_record()
        match = re.search(r"^record main machine (\d+) (\d+) (\w{32}) (\d+) (\d+)$", text, re.M)
        _, _, digest, d_count, d_values = match.groups()
        t_count, t_values = int(match.group(1)), int(match.group(2))
        d_count, d_values = int(d_count), int(d_values)
        header = match.group(0)
        source = re.search(r"^src (.+)$", text, re.M).group(0)

        def changed_header(new_d_count=d_count, new_d_values=d_values):
            return "record main machine %d %d %s %d %d" % (
                t_count, t_values, digest, new_d_count, new_d_values)

        larger = {
            "more insns": text.replace(header, changed_header(d_count + 1)).replace(
                source + "\n", source + " %d -1 1\n" % d_count),
            "more values": text.replace(header, changed_header(new_d_values=d_values + 1)),
        }
        for label, table in larger.items():
            with self.subTest(label=label):
                done = self.with_table(table, app=MUTATION_APP, DCC_MIR_KVIEW_REPORT="1", **MUTATION)
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertIn("kview: fired main record 0\n", done.stderr)
                self.assertIn("kview: restored main digest ok\n", done.stderr)

        invalid = {
            "a value beyond the view's own next_value": text.replace(
                header, changed_header(new_d_values=d_values - 1)),
            "a value beyond next_value": text.replace("end\n", "ovr 5 src1=999\nend\n"),
        }
        for label, table in invalid.items():
            with self.subTest(label=label):
                done = self.with_table(table, app=MUTATION_APP, DCC_MIR_KVIEW_REPORT="1", **MUTATION)
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertIn("kview: skipped main record 0 exceeds lowered MIR\n", done.stderr)
                self.assertNotIn("kview: fired", done.stderr)
                self.assertEqual((self.work / "out.mac").read_text().split("\n", 1)[1], mutated)

    def test_generator_allows_an_oversized_spilled_view_and_labels(self):
        insn = dict(op="0")
        cases = {
            "insns": (hand_dump("f", [insn, insn], site="spilled"),
                      hand_dump("f", [insn], site="spilled"), "f:spilled"),
            "values": (hand_dump("f", [insn], next_value=9, site="spilled"),
                       hand_dump("f", [insn], site="spilled"), "f:spilled"),
            "labels": (hand_dump("f", [insn], label_bound=4),
                       hand_dump("f", [insn], next_label=3), "f"),
        }
        for label, (d_text, t_text, spec) in cases.items():
            with self.subTest(label):
                (self.work / "d.dump").write_text(d_text)
                (self.work / "t.dump").write_text(t_text)
                _, done = self.generate(self.work / "d.dump", self.work / "t.dump", spec)
                self.assertEqual(done.returncode, 0)

    def test_generator_allows_an_oversized_machine_view(self):
        insn = dict(op="0")
        (self.work / "d.dump").write_text(hand_dump("f", [insn, insn], next_value=2))
        (self.work / "t.dump").write_text(hand_dump("f", [insn]))
        table, done = self.generate(self.work / "d.dump", self.work / "t.dump", "f")
        self.assertIn("record f machine 1 1 ", table.read_text())
        self.assertIn(" 2 2\n", table.read_text())
        self.assertEqual(done.returncode, 0)

    def test_view_that_renumbers_values_keeps_the_caches_coherent(self):
        # A no-op index expression gives main more values than the exact form. DCC_MIR_CACHE_VERIFY
        # compares cached def-use answers with a fresh scan across both apply and restore.
        original = (ROOT / "tests" / "tmalloch.c").read_text()
        changed = original.replace("q[i] = (unsigned char)i;", "q[i + 0 * i] = (unsigned char)i;")
        self.assertNotEqual(changed, original)
        (self.work / "orig.c").write_text(original)
        (self.work / "chg.c").write_text(changed)
        expected, _ = self.dcc(self.work / "orig.c", DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        generic, _ = self.dcc(self.work / "chg.c", DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"))
        self.assertNotEqual(generic, expected)
        table, _ = self.generate(self.work / "D.dump", self.work / "T.dump", "main")
        self.assertRegex(table.read_text(), r"\nval [^\n]*\n")
        viewed, log = self.dcc(self.work / "chg.c", DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1",
                               DCC_MIR_CACHE_VERIFY="1", DCC_MIR_QUERY_CACHE_VERIFY="1")
        self.assertIn("kview: fired main record 0\n", log)
        self.assertNotIn("MISMATCH", log)
        self.assertEqual(viewed, expected)


    def test_dump_numbers_the_calls_of_a_long_function_name(self):
        name = "z" * 63
        source = re.sub(r"\bzero\b", name, (ROOT / "tests" / "catalan.c").read_text())
        (self.work / "c.c").write_text(source)
        self.dcc(self.work / "c.c", DCC_MIR_KVIEW_DUMP=str(self.work / "c.dump"))
        calls = [int(n) for n in re.findall(r"^function %s site spilled call (\d+) " % name,
                                            (self.work / "c.dump").read_text(), re.M)]
        self.assertGreater(len(calls), 1)
        self.assertEqual(calls, list(range(len(calls))))

    def test_digest_ignores_unrelated_declarations_but_not_layout(self):
        base = self.digests(POINTERS)
        self.assertEqual(set(base), {"sum", "main"})
        self.assertEqual(self.digests(UNRELATED + POINTERS), base)
        bigger = self.digests(BIGGER)
        self.assertNotEqual(bigger["sum"], base["sum"])


if __name__ == "__main__":
    unittest.main()
