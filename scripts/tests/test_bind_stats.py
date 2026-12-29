import argparse
import importlib.util
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "bind_stats", ROOT / "scripts" / "bind-stats.py")
bind_stats = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(bind_stats)

DCC = ROOT / "dcc"
SOURCE = "int g;\nvoid f(void) { { int a = 1; g = a + 1; } }\nint main(void) { f(); return 0; }\n"


def compile_source(env_value):
    env = {k: v for k, v in os.environ.items() if k != "DCC_BIND_STATS"}
    if env_value is not None:
        env["DCC_BIND_STATS"] = env_value
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        source = Path(work) / "t.c"
        source.write_text(SOURCE)
        done = subprocess.run(
            [str(DCC), str(source), "-o", str(Path(work) / "t.mac")],
            env=env, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, check=False)
        done.mac = (Path(work) / "t.mac").read_text(errors="replace")
        return done


class ParseTests(unittest.TestCase):
    def test_parse_sums_counters_across_functions(self):
        text = (
            "; BIND-STATS fn=f M5.array_subscript=1 A5.ident_type_int=3\n"
            "; BIND-STATS fn=g A5.ident_type_int=4\n"
            "; BIND-STATS fn=<unit>\n"
            "unrelated diagnostic A5.ident_type_int=9\n"
        )
        self.assertEqual(
            bind_stats.parse_stats(text),
            {"M5.array_subscript": 1, "A5.ident_type_int": 7})

    def test_aggregate_reports_total_and_apps(self):
        result = bind_stats.aggregate({
            "a.c": {"K.one": 2, "K.two": 0},
            "b.c": {"K.one": 5},
        })
        self.assertEqual(result, {"K.one": (7, ["a.c", "b.c"])})

    def test_seed_list_expands_ranges(self):
        self.assertEqual(bind_stats.seed_list("3-5,9"), [3, 4, 5, 9])

    def test_known_keys_find_every_counter_literal(self):
        source_dir = ROOT / "src" / "dcc"
        literals = set()
        for path in source_dir.glob("*.c"):
            literals.update(re.findall(
                r'"([A-Z][A-Z0-9]*\.[A-Za-z0-9_]+)"',
                path.read_text(encoding="utf-8", errors="replace")))
        keys = bind_stats.known_keys(source_dir)
        self.assertEqual(sorted(literals), keys)
        self.assertIn("M5.array_subscript", keys)

    def test_generator_failure_is_recorded_not_dropped(self):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as name:
            work = Path(name)
            (work / "corpus").mkdir()
            args = argparse.Namespace(
                compiler="none", jobs=1, stack=512, timeout=1, shard=None,
                shard_weights=None, fuzz=["5-6"], configs="default",
                tests_dir=str(work / "corpus"), extended_dir=str(work / "none"),
                work_dir=str(work / "scratch"))
            original = bind_stats.generate_fuzz
            bind_stats.generate_fuzz = lambda seed, directory, generator: None
            try:
                raw = bind_stats.collect(args)
            finally:
                bind_stats.generate_fuzz = original
            self.assertEqual(raw["failures"], [
                "fuzz-5-6/gen/seed5: generator failed",
                "fuzz-5-6/gen/seed6: generator failed"])
            self.assertEqual(raw["compiles"], 2)

    def test_shard_weights_without_shard_is_a_usage_error(self):
        done = subprocess.run(
            [sys.executable, str(ROOT / "scripts" / "bind-stats.py"),
             "--shard-weights", "1,1"],
            text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
        self.assertEqual(done.returncode, 2)
        self.assertIn("--shard-weights needs --shard", done.stderr)


@unittest.skipUnless(DCC.is_file(), "dcc is not built")
class CompilerTests(unittest.TestCase):
    def test_no_stats_without_the_environment_variable(self):
        done = compile_source(None)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("BIND-STATS", done.stderr)

    def test_stats_with_the_environment_variable(self):
        done = compile_source("1")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn("; BIND-STATS fn=f ", done.stderr)
        self.assertEqual(bind_stats.parse_stats(done.stderr).get(
            "M1.alias_rewrite"), 1)

    def test_output_is_identical_with_and_without_stats(self):
        plain = compile_source(None)
        counted = compile_source("1")
        self.assertEqual(plain.stdout, counted.stdout)
        self.assertEqual(plain.mac, counted.mac)


class PartitionTests(unittest.TestCase):
    def test_every_item_exactly_once_and_proportional(self):
        items = list(range(40))
        shares = bind_stats.partition(items, [3, 1])
        self.assertEqual(sorted(shares[0] + shares[1]), items)
        self.assertEqual((len(shares[0]), len(shares[1])), (30, 10))
        self.assertEqual(shares, bind_stats.partition(items, [3, 1]))

    def test_equal_weights_alternate(self):
        shares = bind_stats.partition(list("abcdef"), [1, 1, 1])
        self.assertEqual(sorted(sum(shares, [])), list("abcdef"))
        self.assertEqual([len(share) for share in shares], [2, 2, 2])


PROGRAMS = {
    "p1.c": "int main(void) { int x = 1; { int y = x; int x = 2; y += x; return y - 3; } }\n",
    "p2.c": "struct S { int a; long b; };\nint main(void) { struct S s; s.a = 1; { char c = 2; s.b = c; } return s.a - 1; }\n",
    "p3.c": "int main(void) { int a[4]; int i; for (i = 0; i < 4; ++i) a[i] = i; { int a2 = a[2]; return a2 - 2; } }\n",
    "p4.c": "unsigned long g;\nint main(void) { g |= 4; return 0; }\n",
}


@unittest.skipUnless(DCC.is_file(), "dcc is not built")
class ShardTests(unittest.TestCase):
    def run_script(self, work, *extra):
        command = [
            sys.executable, str(ROOT / "scripts" / "bind-stats.py"),
            "--compiler", str(DCC), "--jobs", "2",
            "--tests-dir", str(work / "corpus"),
            "--extended-dir", str(work / "missing"),
            "--work-dir", str(work / "scratch"), "--configs", "default,nonarrow",
            "--no-keys-scan", *extra]
        done = subprocess.run(command, text=True, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, check=False)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done

    def tsv(self, work, name):
        return (work / name).read_bytes()

    def test_sharded_merge_matches_unsharded_run(self):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as name:
            work = Path(name)
            (work / "corpus").mkdir()
            for app, text in PROGRAMS.items():
                (work / "corpus" / app).write_text(text)
            self.run_script(work, "--output", str(work / "whole.tsv"))
            self.assertGreater(len(self.tsv(work, "whole.tsv").splitlines()), 1)
            for weights in ("1,1", "3,1"):
                for index in (0, 1):
                    self.run_script(
                        work, "--shard", "%d/2" % index, "--shard-weights", weights,
                        "--raw", str(work / ("raw%d.json" % index)),
                        "--output", str(work / "part.tsv"))
                done = self.run_script(
                    work, "--merge", str(work / "raw0.json"), str(work / "raw1.json"),
                    "--output", str(work / "merged.tsv"))
                self.assertEqual(self.tsv(work, "whole.tsv"),
                                 self.tsv(work, "merged.tsv"), weights)
                self.assertIn("compiles: 8, failures: 0",
                              done.stdout.splitlines()[-2])

    def test_merge_rejects_a_repeated_app(self):
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as name:
            raw = Path(name) / "raw.json"
            raw.write_text('{"rev": "x", "per_cell": {"tests|default": {"a.c": {}}},'
                           ' "failures": [], "compiles": 1}')
            done = subprocess.run(
                [sys.executable, str(ROOT / "scripts" / "bind-stats.py"),
                 "--merge", str(raw), str(raw), "--output", str(Path(name) / "o.tsv")],
                text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
            self.assertNotEqual(done.returncode, 0)
            self.assertIn("duplicate app", done.stderr)


if __name__ == "__main__":
    unittest.main()
