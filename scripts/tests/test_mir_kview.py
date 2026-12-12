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


def hand_dump(function, insns, next_value=1, next_label=1, label_bound=0):
    """A dump with one block of the given insns (dicts over DUMP_FIELDS; the rest 0)."""
    lines = ["kview-dump 1", "function %s site machine call 0 insns %d next_value %d next_label %d label_bound %d "
             "digest %s" % (function, len(insns), next_value, next_label, label_bound, "0" * 32)]
    for number, insn in enumerate(insns):
        lines.append("i %d %s" % (number, " ".join("%s=%s" % (f, insn.get(f, "" if f in ("n", "bn") else "0"))
                                                   for f in DUMP_FIELDS)))
    return "\n".join(lines + ["end", ""])


def c_unquote(literal):
    """The bytes (as one character each) of a C string literal made of plain characters and \\ooo or \\x escapes."""
    return re.sub(r"\\([0-7]{3}|.)", lambda m: chr(int(m.group(1), 8)) if len(m.group(1)) == 3 else m.group(1),
                  literal[1:-1])

# tphi's main is matched whole by an exact kernel; making its first constant 99 defeats that kernel.
KERNEL_APP = "tphi"
MUTATION = {"DCC_MIR_MACHINE_MUTATE_FUNCTION": "main", "DCC_MIR_MACHINE_MUTATE": "2:immediate:99"}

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

    def invoke(self, source, flags=(), **env):
        full = {k: v for k, v in os.environ.items() if not k.startswith("DCC_")}
        full.update(env)
        return subprocess.run([str(DCC), "-I", str(ROOT), *flags, str(source), "-o", str(self.work / "out.mac")],
                              cwd=str(self.work), env=full, text=True, capture_output=True, check=False, timeout=60)

    def dcc(self, source, flags=(), **env):
        done = self.invoke(source, flags, **env)
        self.assertEqual(done.returncode, 0, done.stderr)
        text = (self.work / "out.mac").read_text().split("\n", 1)[1]  # the first line names the build
        return text, done.stderr

    def app(self, **env):
        return self.dcc(ROOT / "tests" / (KERNEL_APP + ".c"), **env)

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
        """A table whose one record brings the mutated tphi main back to its kernel, and the two outputs."""
        unmutated, _ = self.app(DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        mutated, _ = self.app(DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"), **MUTATION)
        table, _ = self.generate(self.work / "D.dump", self.work / "T.dump", "main")
        return table.read_text(), unmutated, mutated

    def with_table(self, text, **env):
        path = self.work / "case.kvt"
        path.write_text(text)
        return self.invoke(ROOT / "tests" / (KERNEL_APP + ".c"), DCC_MIR_KVIEW_TABLE=str(path), **env)

    def test_every_insn_member_is_in_the_field_table(self):
        header = (ROOT / "src/dcc/dcc_mir_internal.h").read_text()
        body = re.search(r"struct MirInsn \{(.*?)\n\};", header, re.S).group(1)
        members = set(re.findall(r"(\w+)(?:\[\w+\])?(?:, \w+(?:\[\w+\])?)*;", re.sub(r"/\*.*?\*/", "", body, flags=re.S)))
        table = set(re.findall(r'KVF\("\w+", (\w+)', (ROOT / "src/dcc/dcc_mir_kview.c").read_text()))
        self.assertEqual(members, table)

    def test_checked_in_data_matches_the_generator(self):
        done = subprocess.run(["python3", str(GEN), "--inc", str(DATA), "--check"], text=True, capture_output=True,
                              check=False, timeout=60)
        self.assertEqual(done.returncode, 0, done.stdout)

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
        unmutated, _ = self.app()
        for name in ("D.dump", "T.dump"):
            self.assertFalse((self.work / name).exists())
        self.app(DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        mutated, _ = self.app(DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"), **MUTATION)
        self.assertNotEqual(mutated, unmutated)
        self.assertGreater(len(mutated), len(unmutated))
        table = self.work / "t.kvt"
        done = subprocess.run(["python3", str(GEN), "--table", str(table), "--parent", str(self.work / "D.dump"),
                               "--typed", str(self.work / "T.dump"), "main"], text=True, capture_output=True,
                              check=False, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        viewed, log = self.app(DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1", **MUTATION)
        self.assertEqual(viewed, unmutated)
        self.assertIn("kview: fired main record 0\n", log)
        self.assertIn("kview: restored main digest ok\n", log)
        # the record is bound to the mutated MIR: the unmutated function never takes the view
        _, log = self.app(DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1")
        self.assertNotIn("kview: fired", log)
        # and a different mutation of the same function does not match it either
        other, log = self.app(DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1",
                              DCC_MIR_MACHINE_MUTATE_FUNCTION="main", DCC_MIR_MACHINE_MUTATE="2:immediate:98")
        self.assertNotEqual(other, unmutated)
        self.assertRegex(log, r"kview: tried main no record \(1 record\(s\) of this function do not match")

    def test_view_feeds_the_spilled_semantic_kernels(self):
        # count_open is an exact semantic kernel of the spilled selector; changing its increment's constant makes the
        # kernel reject, and a record taken from the original MIR brings the kernel's output back.
        original = (ROOT / "tests" / "tpeepi.c").read_text()
        changed = original.replace("++open;", "open = open + 2;")
        self.assertNotEqual(changed, original)
        (self.work / "orig.c").write_text(original)
        (self.work / "chg.c").write_text(changed)
        expected, _ = self.dcc(self.work / "orig.c", DCC_MIR_KVIEW_DUMP=str(self.work / "D.dump"))
        generic, _ = self.dcc(self.work / "chg.c", DCC_MIR_KVIEW_DUMP=str(self.work / "T.dump"))
        self.assertNotEqual(generic, expected)
        table = self.work / "s.kvt"
        done = subprocess.run(["python3", str(GEN), "--table", str(table), "--parent", str(self.work / "D.dump"),
                               "--typed", str(self.work / "T.dump"), "count_open:spilled"], text=True,
                              capture_output=True, check=False, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        viewed, log = self.dcc(self.work / "chg.c", DCC_MIR_KVIEW_TABLE=str(table), DCC_MIR_KVIEW_REPORT="1")
        self.assertEqual(viewed, expected)
        self.assertIn("kview: fired count_open record 0\n", log)
        self.assertIn("kview: restored count_open digest ok\n", log)

    def test_every_declared_and_alias_member_is_in_a_digest_table(self):
        header = (ROOT / "src/dcc/dcc_mir_internal.h").read_text()
        body = re.search(r"struct MirFunction \{(.*?)\n\};", header, re.S).group(1)
        members = set(re.findall(r"\b((?:declared|alias)_\w+)", re.sub(r"/\*.*?\*/", "", body, flags=re.S)))
        source = (ROOT / "src/dcc/dcc_mir_kview.c").read_text()
        tables = set(re.findall(r"\bKV[CS]\(((?:declared|alias)_\w+),", source))
        # capacities are allocation sizes; alias_census exists only under DCC_BIND_STATS
        self.assertEqual(members - {"declared_capacity", "alias_capacity", "alias_census"}, tables)

    def test_digest_covers_the_options_the_kernels_read(self):
        self.assertNotEqual(self.digests(POINTERS)["sum"], self.digests(POINTERS, ("-fstack-check",))["sum"])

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
        self.assertIn("src 0 0 75\n", text)
        cases = {
            "overlapping runs": "src 0 0 40 20 20 55\n",
            "under-covered": "src 0 0 74\n",
            "over-covered": "src 0 0 80\n",
            "run beyond the lowered MIR": "src 0 5 75\n",
        }
        for label, runs in cases.items():
            with self.subTest(label):
                done = self.with_table(text.replace("src 0 0 75\n", runs), **MUTATION)
                self.assertNotEqual(done.returncode, 0)
                self.assertIn("corrupt kernel view record", done.stderr)

    def test_view_larger_than_the_lowered_mir_is_refused(self):
        text, _, mutated = self.mutated_record()
        header = re.search(r"^record main machine 75 48 (\w{32}) 75 48$", text, re.M).group(0)
        cases = {
            "more insns": text.replace(header, header[:-5] + "76 48").replace("src 0 0 75\n", "src 0 0 75 75 -1 1\n"),
            "more values": text.replace(header, header[:-5] + "75 49"),
            "a value beyond the view's own next_value": text.replace(header, header[:-2] + "47"),
            "a label beyond next_label": text.replace("end\n", "ovr 2 op=27\novr 2 label=999\nend\n"),
            "a value beyond next_value": text.replace("end\n", "ovr 5 src1=999\nend\n"),
        }
        for label, table in cases.items():
            with self.subTest(label):
                done = self.with_table(table, DCC_MIR_KVIEW_REPORT="1", **MUTATION)
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertIn("kview: skipped main record 0 exceeds lowered MIR\n", done.stderr)
                self.assertNotIn("kview: fired", done.stderr)
                self.assertEqual((self.work / "out.mac").read_text().split("\n", 1)[1], mutated)

    def test_generator_rejects_a_view_larger_than_the_lowered_mir(self):
        insn = dict(op="0")
        cases = {
            "insns": (hand_dump("f", [insn, insn]), hand_dump("f", [insn])),
            "values": (hand_dump("f", [insn], next_value=9), hand_dump("f", [insn])),
            "labels": (hand_dump("f", [insn], label_bound=4), hand_dump("f", [insn], next_label=3)),
        }
        for label, (d_text, t_text) in cases.items():
            with self.subTest(label):
                (self.work / "d.dump").write_text(d_text)
                (self.work / "t.dump").write_text(t_text)
                _, done = self.generate(self.work / "d.dump", self.work / "t.dump", "f", expect=1)
                self.assertIn("exceeds the lowered MIR", done.stderr)

    def test_view_that_renumbers_values_keeps_the_caches_coherent(self):
        # An extra no-op term in the source gives main more insns and shifted value numbers than the kernel's MIR;
        # DCC_MIR_CACHE_VERIFY compares every cached def-use answer with a fresh scan, so a view that is applied or
        # restored without invalidating the caches is reported there (fatal).
        original = (ROOT / "tests" / (KERNEL_APP + ".c")).read_text()
        changed = original.replace("prev1 + prev2;", "(prev1 + prev2) + 0 * i;")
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
