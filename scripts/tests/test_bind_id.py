from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_bind_audit import INLINE_BODY, INLINE_CALLS, PROBE_FRAME, REENTRY_LABEL, SHADOW  # noqa: E402


ROOT = Path(__file__).resolve().parents[2]
DCC = ROOT / "dcc"
FLAGS = ((), ("-g",), ("-gline",), ("-fno-narrow",))

SHADOWING = """\
int g;
int n;
int main(int argc, char **argv)
{
    int m = argc + 3;
    {
        int n = 2, k;
        int m = 4;
        for (k = 0; k < 3; k++) { int n = k; { int m = n; g += m; } g += n; }
        g += n + m;
    }
    { int n = 1; { int n = 2; g += n; } g += n; }
    { int n = 3; g += n; }
    switch (m) { case 4: { int e = 1; g += e; } default: { int e = 2; g += e; } }
    return g + n;
}
"""

STATIC_VLA_FOR_INIT = """\
int printf(const char *, ...);
int main(int argc, char **argv)
{
    int n = argc + 3;
    {
        static int s = 7;
        int vla[n];
        int i;
        for (int j = 0; j < 2; j++) { vla[j] = j + s; }
        for (i = 0; i < 2; i++) { int t = vla[i]; s += t; }
        printf("%d\\n", s);
    }
    return 0;
}
"""

DEAD_NO_LABEL = """\
int g;
int main(void)
{
    g = 1;
    return g;
    { int a = 1; int b = 2; g = a + b; }
}
"""

UNINIT_ADDR_REGISTER = """\
int sink(int *p);
int main(int argc, char **argv)
{
    int r = 0;
    {
        int u;
        register int i;
        int a;
        u = argc;
        for (i = 0; i < 4; i++) { int w; w = i + u; r += w; w++; r -= w--; }
        sink(&a);
        r += a + u;
    }
    return r;
}
"""


NAME_LOOKALIKES = """\
enum { ALPHA = 7, BETA };
int g;
int main(int argc, char **argv)
{
    int r = 0;
    {
        int stdin = argc;
        int BETA = 3;
        r += stdin + BETA;
        r += sizeof(stdin) + sizeof BETA;
        stdin++;
        r -= BETA--;
    }
    { long ALPHA = argc; r += (int)ALPHA; ALPHA += 2; r += (int)ALPHA; }
    { int g = 5; { int g = 6; r += g; } r += g; }
    { int g = 1; { char g = 2; g++; r += g; } r += g; }
    return r + g;
}
"""

SLICE_SHAPES = """\
int sink(int *p);
int g;
int main(int argc, char **argv)
{
    int r = 0, k;
    { int a = argc; r += a; a++; r -= a--; }
    { unsigned char c = 3; c += argc; r += c; }
    { long l = argc; l *= 3; r += (int)l; }
    { int a = 1; { int a = 2; r += a; } { int a = 3; a += 1; r += a; } r += a; }
    { int a; a = argc; sink(&a); r += a; }
    { register int q = argc; q++; r += q; }
    for (k = 0; k < 3; k++) { int s = k * 2; r += s; if (s > 2) { int s2 = s - 1; r += s2; } }
    switch (argc) { case 1: { int e = 1; r += e; } break; default: { int e = 2; r += e; } }
    while (r > 100) { int w = r / 2; r = w; }
    return r;
}
"""

EXCLUDED_SHAPES = """\
int sink(int *p);
int main(int argc, char **argv)
{
    int r = 0;
    { static int s = 1; s += argc; r += s; }
    { int arr[3]; arr[0] = argc; r += arr[0]; }
    { int *p = &r; *p += 1; }
    { volatile int v = argc; r += v; }
    { const int c = 4; r += c; }
    { struct { int a; int b; } st; st.a = argc; r += st.a; }
    { int n = argc + 2; int vla[n]; vla[0] = 1; r += vla[0]; }
    for (int i = 0; i < 2; i++) { r += i; }
    return r;
}
"""


def compile_source(source, flags=(), audit=False):
    env = {k: v for k, v in os.environ.items()
           if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS")}
    env["DCC_BIND_STATS"] = "1"
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        path = Path(work) / "t.c"
        path.write_text(source)
        done = subprocess.run(
            [str(DCC), str(path), "-o", str(Path(work) / "t.mac"), *flags],
            env=env, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, check=False)
        out = Path(work) / "t.mac"
        done.mac = out.read_text(errors="replace").replace(work, "W") if out.exists() else ""
        return done


def counter(done, key):
    return sum(int(v) for v in re.findall(r"\b%s=(\d+)" % re.escape(key), done.stderr))


class BindIdTests(unittest.TestCase):
    def counters(self, source, flags=()):
        done = compile_source(source, flags)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertEqual(counter(done, "S2c2.double_publish"), 0)
        return {key: counter(done, "S2c2." + key)
                for key in ("ids", "published", "unpublished_at_function_end")}

    def identical(self, source):
        for flags in FLAGS:
            plain = compile_source(source, flags)
            audited = compile_source(source, flags, audit=True)
            self.assertEqual(audited.returncode, plain.returncode, audited.stderr)
            self.assertNotIn("internal error", audited.stderr)
            self.assertNotIn("bind audit", audited.stderr)
            self.assertEqual(audited.mac, plain.mac, flags)

    def test_every_replayed_declaration_is_published_once(self):
        shapes = {
            "shadowing": (SHADOWING, 10),
            "switch_loop_static_vla_register": (SHADOW, 10),
            "static_vla_for_init": (STATIC_VLA_FOR_INIT, 5),
            "repeated_inline_calls": (INLINE_CALLS, 5),
            "uninit_addr_register": (UNINIT_ADDR_REGISTER, 4),
            "frame_probe": (PROBE_FRAME, 3),
            "reentry_label": (REENTRY_LABEL, 1),
            "inline_body": (INLINE_BODY, 1),
        }
        for name, (source, ids) in shapes.items():
            with self.subTest(name):
                for flags in FLAGS:
                    got = self.counters(source, flags)
                    self.assertEqual(got["ids"], ids, flags)
                    self.assertEqual(got["published"], ids, flags)
                    self.assertEqual(got["unpublished_at_function_end"], 0, flags)

    def test_dead_statement_without_label_stays_unpublished(self):
        got = self.counters(DEAD_NO_LABEL)
        self.assertEqual(got, {"ids": 2, "published": 0, "unpublished_at_function_end": 2})

    def test_gate_probe_does_not_publish(self):
        got = self.counters(PROBE_FRAME)
        self.assertEqual(got["published"], got["ids"])
        self.assertEqual(got["unpublished_at_function_end"], 0)
        self.assertGreater(counter(compile_source(PROBE_FRAME), "P2.block_probe_mir"), 0)

    def test_output_is_independent_of_the_audit(self):
        for name, source in (("shadowing", SHADOWING), ("static_vla_for_init", STATIC_VLA_FOR_INIT),
                             ("dead", DEAD_NO_LABEL), ("reentry", REENTRY_LABEL),
                             ("inline_calls", INLINE_CALLS), ("inline_body", INLINE_BODY),
                             ("uninit", UNINIT_ADDR_REGISTER), ("probe", PROBE_FRAME)):
            with self.subTest(name):
                self.identical(source)

    def test_audit_compare_runs_only_when_asked_but_bind_always(self):
        plain = compile_source(SHADOWING)
        audited = compile_source(SHADOWING, audit=True)
        self.assertEqual(counter(plain, "S2c1.audit_decls"), 0)
        self.assertGreater(counter(audited, "S2c1.audit_decls"), 0)
        self.assertGreater(counter(plain, "S2c1.bind_spans"), 0)

    def test_identity_pass_resolves_slice_locals_and_agrees_with_m1(self):
        sources = (("shadowing", SHADOWING), ("shapes", SLICE_SHAPES),
                   ("lookalikes", NAME_LOOKALIKES), ("uninit", UNINIT_ADDR_REGISTER),
                   ("shadow", SHADOW))
        for name, source in sources:
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertNotIn("internal error", done.stderr)
                    self.assertGreater(counter(done, "S2c2.id_insns"), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)

    def test_identity_pass_output_is_independent_of_the_shadow_check(self):
        for name, source in (("shapes", SLICE_SHAPES), ("lookalikes", NAME_LOOKALIKES)):
            with self.subTest(name):
                self.identical(source)

    def test_excluded_declarations_carry_no_identity(self):
        done = compile_source(EXCLUDED_SHAPES, audit=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertEqual(counter(done, "S2c2.id_insns"), 0)
        self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)

    def test_block_scope_fixtures_publish_everything_they_replay(self):
        for name in ("tblkshd.c", "tblkhide.c", "tblkbind.c", "tblkstor.c"):
            path = ROOT / "tests" / name
            if not path.exists():
                continue
            with self.subTest(name):
                done = compile_source(path.read_text())
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertGreater(counter(done, "S2c2.published"), 0)
                self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                if name != "tblkstor.c":
                    self.assertGreater(counter(done, "S2c2.id_insns"), 0)
                self.assertEqual(counter(done, "S2c2.ids"),
                                 counter(done, "S2c2.published") +
                                 counter(done, "S2c2.unpublished_at_function_end"))


if __name__ == "__main__":
    unittest.main()
