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
    { volatile int v = argc; r += v; }
    { const int c = 4; r += c; }
    { struct { int a; int b; } st; st.a = argc; r += st.a; }
    { int n = argc + 2; int vla[n]; vla[0] = 1; r += vla[0]; }
    return r;
}
"""

FOR_INIT_SHADOW = """\
int i = 100;
int g;
int sink(int *p);
int f(int a)
{
    int t = 0;
    for (int i = 0; i < 3; i++) t += i * a;
    for (int i = 0; i < 4; i++) { if (a) t += i; else t -= i; }
    for (int i = 0; i < 2; ++i) { t += i; { int i = t; g += i; } }
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < 2; i++)
                t += i + k;
    return t + i;
}
int main(int argc, char **argv)
{
    int i = 7, t = 0;
    for (int i = 0; i < argc + 2; i++) { t += i; { int j = i; t += j; } }
    for (int i = 0; i < 2; i++) { int s = i; for (int i = s; i < 3; i++) t += i; }
    for (int i = 0; i < 3; i++) { sink(&i); t += i; }
    return t + i + f(argc) + g;
}
"""

FOR_INIT_EXPRS = """\
int g;
int h(int v);
int f(int a, int b)
{
    int t = 0;
    for (int i = a ? 1 : 2; i < (b ? 5 : 3); i++) t += i;
    for (int i = a && b; i < (a || b) + 3; i++) t += i;
    for (int i = 0, j = a ? 9 : 8; i < j; i++, j--) t += i * j;
    for (int i = h(a ? 1 : 2), j = i + 1; i < j + b; i++) t += i;
    for (int i = (a, b); i < 4 && t < 50; i++) t += i;
    for (int i = 0, j = 5, *p = &t; i < j; i++) *p += j - i;
    return t;
}
int main(int argc, char **argv)
{
    return f(argc, argc + 1) + g;
}
int h(int v) { g += v; return v; }
"""

FOR_INIT_TYPES = """\
typedef unsigned char u8;
int g;
int f(int a)
{
    int t = 0;
    for (char c = 0; c < 4; c++) t += c;
    for (signed char c = 3; c > 0; c--) t += c;
    for (unsigned char c = 0; c < 4; c++) t += c;
    for (short s = 0; s < 4; s++) t += s;
    for (unsigned short s = 0; s < 4; s++) t += s;
    for (unsigned u = 0; u < 4; u++) t += (int)u;
    for (long l = 0; l < a + 3; l++) t += (int)l;
    for (unsigned long l = 0; l < 3; l++) t += (int)(l * a);
    for (u8 c = 0, d = 3; c < d; c++) t += c + d;
    for (int i = 0; i < 4; i++) { u8 c = (u8)i; t += c; }
    return t;
}
int main(int argc, char **argv)
{
    return f(argc) + g;
}
"""

FOR_INIT_CONTEXTS = """\
int g;
int sink(int *p);
static inline int sq(int v)
{
    int t = 0;
    for (int i = 0; i < v; i++) t += i;
    return t;
}
int f(int a)
{
    int t = 0;
    switch (a) {
    case 1:
        for (int i = a ? 1 : 2; i < 4; i++) t += i;
        break;
    default:
        for (int i = 0; i < 3; i++) { t += i; }
    }
    for (struct S { int x; } s = { 1 }; s.x < 4; s.x++) t += s.x;
    for (enum { A1, B1 = 3 } e = A1; e < B1; e++) t += e;
    for (int i = 0, k = (int)sizeof(struct T { int y; }); i < k; i++) t += i;
    for (int i = 0; i < 3; i++) { struct U { int z; } u = { i }; t += u.z; }
    while (a--) for (int i = 0; i < 3; i++) { t += i; if (t > 20) break; }
    do { for (int i = 0; i < 3; i++) { if (t > 30) continue; t += i; } } while (t < 5);
    if (a > 100) { for (int i = 0; i < a; i++) t += i; } else { for (int i = 0; i < 2; i++) t += i; }
    for (int i = 0; ; i++) { if (i > a) return i + t; g += i; }
}
int main(int argc, char **argv)
{
    return f(argc) + sq(argc) + sq(argc + 1);
}
"""

FOR_INIT_MIXED = """\
int sink(int *p);
int main(int argc, char **argv)
{
    int t = 0, arr[4];
    for (int i = 0; i < 4; i++) arr[i] = i * argc;
    for (int i = 0; i < 4; i++) { int j = i; { int i = j + 1; t += i; } t += arr[i]; }
    for (int i = 0; i < 4; i++) for (int *i2 = &arr[i]; i2 < &arr[4]; i2++) t += *i2;
    for (const int i = 3; t < i; t++) ;
    for (volatile int i = 0; i < 3; i++) t += i;
    for (int i = 0; i < 3; i++) { static int s; s += i; t += s; }
    for (int i = 0; i < argc; i++) { int v[argc]; v[0] = i; t += v[0]; }
    for (int i = 0; i < 3; i++) { float f = (float)i; t += (int)f; }
    return t;
}
"""

FOR_INIT_PROGRAMS = (("shadow", FOR_INIT_SHADOW), ("exprs", FOR_INIT_EXPRS),
                     ("types", FOR_INIT_TYPES), ("contexts", FOR_INIT_CONTEXTS),
                     ("mixed", FOR_INIT_MIXED))
SIZEOF_HIDE = """\
int g;
int arr[5];
int *ptr;
int sc;
long big;
int f(int argc)
{
    int r = 0;
    int vla[argc + 2];
    int *p = arr;
    char buf[7];
    {
        int arr = argc;
        int ptr = 2;
        long vla = 4;
        int p = 3;
        char buf = 1;
        r += sizeof(arr) + sizeof ptr + sizeof(vla) + sizeof p + sizeof buf;
        r += arr + ptr + (int)vla + p + buf;
    }
    for (int sc = 0; sc < 2; sc++) { r += sizeof(sc) + sizeof sc; }
    for (long big = 0; big < 2; big++) { long sc = big; r += sizeof(big) + sizeof(sc); }
    { char arr = 1; { short arr = 2; r += sizeof(arr); } r += sizeof(arr); }
    { char arr = 3; r += sizeof arr; }
    r += sizeof(arr) + sizeof arr[0] + sizeof(vla) + sizeof(p) + sizeof(buf) + sizeof buf[1];
    return r + (sizeof(ptr) == 2) + g;
}
int main(int argc, char **argv)
{
    int r = f(argc);
    { int g = 1; r += sizeof(g) + sizeof g; }
    return r + sizeof(sc) + sizeof(big);
}
"""

MEMBER_BASE = """\
struct S { int a; int b; };
struct S gs;
int h(struct S *p) { return p->a + p->b; }
int main(int argc, char **argv)
{
    struct S s;
    struct S *p = &s;
    int r = 0;
    s.a = argc;
    s.b = 2;
    {
        int s = 5;
        int p = 6;
        r += s + p;
    }
    for (int k = 0; k < 2; k++) { int a = k; r += a + p->a + s.b; }
    { struct S t; struct S *q = &t; t.a = 1; q->b = 2; { int q = 4; r += q + t.a; } r += q->b; }
    { int t = 9; r += t; }
    gs.a = 3;
    { int gs = 1; r += gs; }
    r += gs.a + h(&s) + h(p);
    return r;
}
"""

POINTER_HIDE = """\
struct pt { int x; int y; };
union uu { int i; char c; };
int pr(int v);
int g = 7;
int ga[4] = {1, 2, 3, 4};
int hide(int *q, int s)
{
    int r = 0;
    int a[3];
    struct pt st;
    a[0] = 1; a[1] = 2; a[2] = 3;
    st.x = 5; st.y = 6;
    { int *s2 = &r; *s2 += s; }
    { int *a2 = ga; r += a2[1]; a2++; r += *a2; }
    { int *q2 = &g; r += *q2; q2 = q; r += *q2; }
    { struct pt *st2 = &st; r += st2->x + st2->y; st2->x = 9; }
    { int *q = ga; r += q[2]; q++; r += *q; }
    { int *s = &r; *s += 1; }
    { int *a = ga + 3; r += *a; }
    r += a[0] + a[2];
    { int **pp = &q; r += **pp; }
    { struct pt *sp = &st; struct pt **spp = &sp; r += (*spp)->y; }
    { union uu u; union uu *up = &u; up->i = 3; r += up->i; }
    return r + st.x + s;
}
int main(void) { int arr[4]; arr[0] = 10; return pr(hide(arr, 2)); }
"""

POINTER_FORMS = """\
int pr(int v);
int sink(int *p) { return *p; }
int lists(int n)
{
    int r = 0, buf[4], i;
    for (i = 0; i < 4; i++) buf[i] = i + n;
    { int *p = buf, *q = buf + 2, k = 1; r += *p + *q + k; p++; q--; r += *p + *q; }
    { int *p = buf, v = 3; *p++ = v; *p++ = v + 1; r += buf[0] + buf[1] + (int)(p - buf); }
    for (int *p = buf; p < buf + 4; p++) r += *p;
    for (int *p = buf, *e = buf + 4; p != e; ++p) { *p += 1; }
    for (int *p = buf; p < buf + 4 && *p < 100; p += 2) r += p[1];
    return r;
}
int calls(int *base, int n)
{
    int r = 0;
    { int *p = base; r += sink(p); r += sink(p + 1); }
    { int *p = &n; r += sizeof(*p) == sizeof(int); return r + sink(p); }
}
int main(void) { int arr[4]; arr[0] = 1; return pr(lists(1)) + pr(calls(arr, 3)); }
"""

POINTER_FLOW = """\
int pr(int v);
int flow(int *v, int n)
{
    int r = 0;
    switch (n) {
    case 1: { int *p = v; r += *p; } break;
    case 2: { int *p = v + 1; r += *p; p++; r += *p; } /* fall through */
    default: { int *p = v + 2; r += *p; }
    }
    { int *p = v; if (n > 5) goto out; r += *p; }
    { int *p = v + 3; r += *p; }
out:
    { int *p = v; r += *p; }
    return r;
}
int sibling(int *v)
{
    int r = 0;
    { int *p = v; { int p2 = 5; int *p3 = &p2; r += *p3; } r += *p; }
    { int *p = v + 1; { int p = 8; r += p; } r += *p; }
    { int p = 4; { int *p = v + 2; r += *p; } r += p; }
    { int *p = v; { int *p = v + 3; r += *p; { int *p = v + 1; r += *p; } } r += *p; }
    return r;
}
int params(int *v, int k)
{
    int r = 0;
    { int *v = &k; r += *v; }
    { int v = 3; r += v; { int *v = &k; r += *v; } }
    { int *k = v; r += *k; }
    { struct pt *v = 0; r += v == 0; }
    return r + *v + k;
}
int tail(int n)
{
    typedef struct pt PT;
    int r = 0;
    { PT s; PT *p = &s; p->x = n; p->y = n + 1; r += p->x + p->y; }
    { struct qq { int a; } q; struct qq *p = &q; p->a = 2; r += p->a; }
    { int *p = &n; typedef int I; I *p2 = p; r += *p2; }
    return r;
}
int main(void)
{
    int arr[4];
    arr[0] = 1;
    return pr(flow(arr, 1)) + pr(flow(arr, 9)) + pr(sibling(arr)) + pr(params(arr, 4)) + pr(tail(3));
}
"""
POINTER_FLOW = "struct pt { int x; int y; };\n" + POINTER_FLOW

POINTER_STATIC_HIDE = """\
struct S { int a; int b; };
int b[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
struct S sv[3] = { {1, 2}, {3, 4}, {5, 6} };
char cb[4] = { 'a', 'b', 'c', 'd' };
int f(int argc)
{
    int cnt = argc;
    static int r = 9;
    static int sa[3] = { 1, 2, 3 };
    static struct S ss = { 4, 5 };
    for (int *r = b + 3; r < b + 5; r++) cnt += *r;
    for (int *sa = b + 1; sa < b + 3; sa++) cnt += *sa;
    for (struct S *ss = sv; ss < sv + 2; ss++) cnt += ss->b;
    return cnt + r + sa[1] + ss.a;
}
int g(int argc)
{
    static struct S r = { 11, 12 };
    int cnt = argc;
    for (char *r = cb + 1, q = 0; q < 2; q++) { cnt += (int)(r - cb); }
    { char *r = cb; cnt += *r; }
    return cnt + r.b;
}
int main(int argc, char **argv) { return f(argc) + g(argc); }
"""

POINTER_EXCLUDED = """\
int g = 3;
int sink(int *p) { return *p; }
int main(void)
{
    int m[2][3];
    int r = 0, v0 = 5, k;
    for (k = 0; k < 3; k++) { m[0][k] = k + 1; m[1][k] = k + 4; }
    { int (*p)[3] = m; r += (*p)[1]; }
    { volatile int *vp = &v0; r += *vp; }
    { int *volatile pv = &v0; r += *pv; }
    { int (*fp)(int *) = sink; r += fp(&v0); }
    { int *a[2]; a[0] = &g; a[1] = &v0; r += *a[0] + *a[1]; }
    { typedef struct tg { int z; } TG; int *p = &g; r += *p; }
    { int *p = &g; r += *p; }
    return r;
}
"""

CALLEE_HIDE = """\
struct S { int a; int b; };
struct S mk(int v) { struct S s; s.a = v; s.b = v + 1; return s; }
int main(int argc, char **argv)
{
    int r = 0;
    { int mk = argc; r += mk; }
    { struct S s = mk(argc); r += s.a + s.b; }
    for (int k = 0; k < 2; k++) { struct S s = mk(k); r += s.b; }
    { int mk2 = 3; r += mk2; }
    r += mk(r).b;
    return r;
}
"""

SIZEOF_INIT = """\
int g;
int f(int argc)
{
    int r = 0;
    for (unsigned i9 = 3; i9 < 5; ++i9) { int f5 = (unsigned short)(0 - sizeof(i9)); r += f5; }
    { int x = argc; int y = (int)sizeof(x); { char x = 1; int z = (int)sizeof x; r += z; } r += x + y; }
    return r;
}
int main(int argc, char **argv)
{
    return f(argc) + g;
}
"""

SIZEOF_PROGRAMS = (("sizeof", SIZEOF_HIDE), ("member_base", MEMBER_BASE),
                   ("callee", CALLEE_HIDE), ("initializer", SIZEOF_INIT))
POINTER_PROGRAMS = (("hide", POINTER_HIDE), ("forms", POINTER_FORMS),
                    ("flow", POINTER_FLOW))
PARENT = ROOT / "build" / "dcc-parent"


def compile_source(source, flags=(), audit=False, compiler=DCC):
    env = {k: v for k, v in os.environ.items()
           if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS")}
    env["DCC_BIND_STATS"] = "1"
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        path = Path(work) / "t.c"
        path.write_text(source)
        done = subprocess.run(
            [str(compiler), str(path), "-o", str(Path(work) / "t.mac"), *flags],
            env=env, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, check=False)
        out = Path(work) / "t.mac"
        text = out.read_text(errors="replace").replace(work, "W") if out.exists() else ""
        done.mac = text.split("\n", 1)[-1]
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

    def test_for_init_locals_carry_identity_and_agree_with_m1(self):
        for name, source in FOR_INIT_PROGRAMS:
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertNotIn("internal error", done.stderr)
                    self.assertNotIn("identity pass and M1", done.stderr)
                    self.assertGreater(counter(done, "S2e1.id_insns_for_init"), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)

    def test_for_init_output_is_independent_of_the_audit(self):
        for name, source in FOR_INIT_PROGRAMS:
            with self.subTest(name):
                self.identical(source)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_for_init_output_matches_the_parent_compiler(self):
        for name, source in FOR_INIT_PROGRAMS:
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)

    def test_residue_census_counts_by_kind(self):
        done = compile_source(FOR_INIT_MIXED)
        self.assertEqual(done.returncode, 0, done.stderr)
        for kind in ("pointer", "volatile", "const", "static", "vla", "float"):
            self.assertGreater(counter(done, "M1.alias_noted." + kind), 0, kind)
        self.assertGreater(counter(done, "M1.alias_noted.for_init"), 0)
        self.assertGreater(counter(done, "M1.alias_noted.slice"), 0)
        self.assertEqual(counter(done, "M1.rewrite.pointer"), 0)
        self.assertGreater(counter(done, "M1.rewrite.volatile"), 0)

    def test_excluded_declarations_carry_no_identity(self):
        done = compile_source(EXCLUDED_SHAPES, audit=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertEqual(counter(done, "S2c2.id_insns"), 0)
        self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)

    def test_pointer_locals_carry_identity_and_agree_with_m1(self):
        for name, source in POINTER_PROGRAMS:
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertNotIn("internal error", done.stderr)
                    self.assertNotIn("identity pass and M1", done.stderr)
                    self.assertGreater(counter(done, "S2e3.id_insns_ptr"), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)
                    for site in ("load.name", "store.name", "unary.name"):
                        self.assertEqual(
                            counter(done, "M1.rewrite_site.pointer." + site), 0, (site, flags))

    def test_pointer_member_bases_resolve_by_identity(self):
        for name, source in (("hide", POINTER_HIDE), ("flow", POINTER_FLOW)):
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertNotIn("identity pass and M1", done.stderr)
                    self.assertGreater(counter(done, "S2e2.id_member_base"), 0, flags)
                    self.assertEqual(counter(
                        done, "M1.rewrite_site.pointer.memberaddr.base_name"), 0, flags)

    def test_pointer_output_is_independent_of_the_audit(self):
        for name, source in POINTER_PROGRAMS:
            with self.subTest(name):
                self.identical(source)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_pointer_output_matches_the_parent_compiler(self):
        for name, source in POINTER_PROGRAMS + (("excluded", POINTER_EXCLUDED),
                                                ("static_hide", POINTER_STATIC_HIDE)):
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)
                    audited = compile_source(source, flags, audit=True)
                    self.assertEqual(audited.mac, old.mac, flags)

    def test_pointer_hiding_a_visible_symbol_stays_name_keyed(self):
        # The build still sees the hidden static, so the frozen symbol would
        # give its type to the pointer's slot: no identity, M1 renames it.
        for flags in FLAGS:
            done = compile_source(POINTER_STATIC_HIDE, flags, audit=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertNotIn("identity pass and M1", done.stderr)
            self.assertEqual(counter(done, "S2e3.id_insns_ptr"), 1, flags)   # the nested block only
            self.assertGreater(counter(done, "S2e3.id_ptr_decls"), 0, flags)

    def test_excluded_pointer_families_stay_name_keyed(self):
        for flags in FLAGS:
            done = compile_source(POINTER_EXCLUDED, flags, audit=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertNotIn("identity pass and M1", done.stderr)
            self.assertEqual(counter(done, "S2e3.id_ptr_decls"), 2, flags)
            for key in ("M1.rewrite.pointer.row", "M1.rewrite.pointer.funcptr",
                        "M1.rewrite.pointer.pointee_volatile", "M1.rewrite.volatile",
                        "M1.rewrite.array.array_of"):
                self.assertGreater(counter(done, key), 0, (key, flags))
            self.assertEqual(counter(done, "M1.rewrite.pointer.data"), 0, flags)
            self.assertEqual(counter(done, "M1.rewrite.pointer.struct"), 0, flags)

    def test_pointer_census_splits_the_residue_by_family(self):
        done = compile_source(POINTER_EXCLUDED)
        self.assertEqual(done.returncode, 0, done.stderr)
        total = counter(done, "M1.rewrite.pointer")
        parts = sum(counter(done, "M1.rewrite.pointer." + sub)
                    for sub in ("data", "struct", "funcptr", "row", "vlastride",
                                "pointee_volatile"))
        self.assertGreater(total, 0)
        self.assertEqual(total, parts)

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

    def test_sizeof_operands_carry_identity_and_agree_with_m1(self):
        for flags in FLAGS:
            done = compile_source(SIZEOF_HIDE, flags, audit=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertNotIn("internal error", done.stderr)
            self.assertGreater(counter(done, "S2e2.id_sizeof"), 0, flags)
            self.assertEqual(counter(done, "M1.rewrite_site.slice.vlasize.name"), 0, flags)
            self.assertEqual(counter(done, "M1.rewrite_site.for_init.vlasize.name"), 0, flags)
            self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
            self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                             counter(done, "S2c2.id_insns"), flags)

    def test_member_base_and_callee_spellings_stay_unconfused(self):
        for name, source in (("member_base", MEMBER_BASE), ("callee", CALLEE_HIDE)):
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertNotIn("internal error", done.stderr)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)

    def test_sizeof_output_is_independent_of_the_audit(self):
        for name, source in SIZEOF_PROGRAMS:
            with self.subTest(name):
                self.identical(source)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_sizeof_output_matches_the_parent_compiler(self):
        for name, source in SIZEOF_PROGRAMS:
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)


if __name__ == "__main__":
    unittest.main()
