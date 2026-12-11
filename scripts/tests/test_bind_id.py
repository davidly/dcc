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
    { volatile int v = argc; r += v; }
    { const int c = 4; r += c; }
    { struct { int a; int b; } st; st.a = argc; r += st.a; }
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

ARRAY_HIDE = """\
struct S { int a; int b; };
enum { EN = 3 };
int garr[2];
int hide(int par, int n)
{
    int sc = n;
    int ar[2];
    int *pt = &sc;
    struct S st;
    int r = 0;
    ar[0] = 1;
    st.a = 2;
    {
        int sc[4];
        int ar[3];
        int pt[2];
        int st[5];
        int par[2];
        int EN[3];
        sc[0] = 1; ar[1] = 2; pt[0] = 3; st[4] = 4; par[1] = 5; EN[2] = 6;
        r += sc[0] + ar[1] + pt[0] + st[4] + par[1] + EN[2];
        r += (int)sizeof sc + (int)sizeof ar + (int)sizeof(pt) + (int)sizeof st;
        {
            char sc[7];
            sc[6] = 9;
            r += sc[6] + (int)(sizeof sc / sizeof sc[0]);
        }
        r += sc[0];
    }
    {
        int garr[3];
        garr[2] = 7;
        r += garr[2];
    }
    return r + sc + ar[0] + *pt + st.a + par + garr[0];
}
int main(int argc, char **argv) { return hide(argc, argc + 2); }
"""

VLA_HIDE = """\
struct S { int a; int b; };
enum { EN = 3 };
int hide(int par, int n)
{
    int sc = n;
    int ar[2];
    int *pt = &sc;
    struct S st;
    int r = 0;
    ar[0] = 1;
    st.a = 2;
    {
        int sc[n];
        int ar[n + 1];
        int pt[n];
        int par[n];
        int EN[n];
        sc[0] = 1; ar[1] = 2; pt[0] = 3; par[1] = 5; EN[2] = 6;
        r += sc[0] + ar[1] + pt[0] + par[1] + EN[2];
        r += (int)sizeof sc + (int)sizeof(ar) + (int)(sizeof pt / sizeof pt[0]);
        {
            long sc[n];
            sc[1] = 70000L;
            r += (int)(sc[1] / 1000L) + (int)sizeof sc;
        }
        r += sc[0];
    }
    return r + sc + ar[0] + *pt + st.a + par;
}
int main(int argc, char **argv) { return hide(argc, argc + 2); }
"""

ARRAY_ROWS = """\
int rows(int n)
{
    int r = 0, i, j;
    {
        int a[n][3];
        int (*p)[3];
        char c[n][2];
        int d[2][3];
        for (i = 0; i < n; i++)
            for (j = 0; j < 3; j++) a[i][j] = i * 3 + j;
        p = a;
        c[0][1] = 3;
        d[1][2] = 4;
        r += (*p)[1] + a[n - 1][2] + (int)sizeof a + c[0][1] + d[1][2];
        r += (int)(sizeof a / sizeof a[0]) + (int)sizeof a[0] + (int)sizeof d[1];
    }
    return r;
}
int main(int argc, char **argv) { return rows(argc + 2); }
"""

ARRAY_ELEMENTS = """\
struct S { int x; int y; };
union U { int i; char c; };
int elems(int n)
{
    int r = 0, q = n;
    {
        int *pa[3];
        struct S sv[2];
        union U uv[2];
        float fv[2];
        pa[0] = &q; pa[1] = &q;
        sv[0].x = 3; sv[1].y = n; uv[1].i = 4;
        fv[0] = 1.5f; fv[1] = 2.5f;
        r += *pa[0] + *pa[1] + sv[0].x + sv[1].y + uv[1].i + (int)(fv[0] + fv[1]);
        {
            struct S vs[n + 1];
            float vf[n];
            int *vp[n];
            vs[0].x = 8; vf[0] = 1.0f; vp[0] = &q;
            r += vs[0].x + (int)vf[0] + *vp[0] + (int)sizeof vs;
        }
    }
    return r;
}
int main(int argc, char **argv) { return elems(argc + 2); }
"""

ARRAY_USES = """\
int sink(int *p, int k);
int uses(int n)
{
    int r = 0, i;
    {
        int a[4];
        int v[n];
        for (i = 0; i < 4; i++) a[i] = i;
        for (i = 0; i < n; i++) v[i] = i + 1;
        r += sink(a, 4) + sink(v, n) + sink(&a[1], 2) + sink(&v[1], 2);
        r += *a + *v + *(a + 2) + *(v + 2) + a[1] + v[1];
        r += (int)(sizeof a / sizeof *a) + (int)(sizeof v / sizeof *v);
        {
            char s[] = "hey";
            int b[5] = {1, 2};
            int c[n + 1];
            c[0] = 1;
            r += s[1] + b[1] + c[0] + (int)sizeof s + (int)sizeof b;
        }
    }
    return r;
}
int sink(int *p, int k) { return p[0] + k; }
int main(int argc, char **argv) { return uses(argc + 2); }
"""

ARRAY_FLOW = """\
int flow(int n)
{
    int r = 0, i;
    for (i = 0; i < 5; i++) {
        int v[n + 1];
        int a[3];
        v[0] = i; a[0] = i;
        if (i == 1) continue;
        if (i == 4) break;
        r += v[0] + a[0] + (int)sizeof v;
        if (i == 2) goto out;
    }
out:
    {
        int w[n + 2];
        w[0] = r;
        if (r > 1000) return w[0];
        switch (r & 3) {
        case 0: { int s[2]; s[0] = 1; r += s[0]; }
        case 1: { int t[n]; t[0] = 2; r += t[0]; break; }
        default: { int s[2]; s[1] = 3; r += s[1]; }
        }
        r += w[0];
    }
    {
back:
        {
            int z[n];
            int zz[2];
            z[0] = r; zz[0] = 1;
            r += z[0] + zz[0];
            if (r < 20) goto back;
        }
    }
    return r;
}
int main(int argc, char **argv) { return flow(argc + 2); }
"""

ARRAY_BUG197 = """\
int main(int argc, char **argv)
{
    int r = 0;
    int arr[3];
    arr[0] = 1;
    arr[1] = 2;
    arr[2] = 3;
    {
        int *p = arr;
        r += p[1];
    }
    {
        int *arr2 = arr;
        int arr[3];
        arr[0] = argc; arr[1] = 4;
        r += arr[1] + arr2[0];
    }
    return r;
}
"""

ARRAY_FIELD_COLLISION = """\
struct S { int a; int b; };
int collide(int n)
{
    int r = 0;
    struct S s[2];
    {
        int a[3];
        struct S *a2 = s;
        s[0].a = 1; s[1].a = n; s[1].b = 2;
        a[0] = 5; a[2] = n;
        r += a[0] + a[2] + a2->a + a2[1].a + a2[1].b;
        {
            struct S a[2];
            a[0].a = 7; a[1].b = 8;
            r += a[0].a + a[1].b + (int)sizeof a;
        }
        {
            int a[n];
            struct S *p = s;
            a[0] = 3;
            r += a[0] + p->a + p[1].a;
        }
    }
    return r;
}
int main(int argc, char **argv) { return collide(argc + 2); }
"""

ARRAY_EXCLUDED = """\
int sink(int v);
int fn1(int v) { return v + 1; }
int fn2(int v) { return v + 2; }
int excl(int n)
{
    int r = 0;
    int g3[2][3];
    g3[1][1] = 4;
    {
        volatile int va[3];
        int (*rp)[3] = g3;
        int (*fa[2])(int);
        static int sa[3];
        int plain[3];
        va[0] = n; fa[0] = fn1; fa[1] = fn2; sa[1] = 2; plain[2] = 3;
        r += va[0] + (*rp)[1] + fa[1](n) + sa[1] + plain[2];
    }
    return r;
}
int main(int argc, char **argv) { return excl(argc + 2); }
"""

ARRAY_MERGE = """\
short g;
int merge(int n)
{
    short m = 0;
    int r = 0, k;
    {
        char m[(n & 3) + 8];
        for (k = 0; k < 8; k++) m[k] = k;
        g = sizeof(m);
        r += m[3];
    }
    for (char i = 2; i < 5; ++i) {
        m = (n & 3) + 4;
        do { m--; r += m; } while (m > 0);
    }
    return r;
}
int main(int argc, char **argv) { return merge(argc + 2); }
"""

ARRAY_SYMNAME = """\
typedef int T3[3];
int f(int n)
{
    int i = 0, k = 0, r = 0;
    unsigned char x[n][3];
    r += (int)(sizeof x / sizeof x[0]);
    for (T3 x; k < 2; k++) {
        r += (int)(sizeof x / sizeof x[0]);
        r += x[1] + (int)sizeof(x);
        for (i = 0; i < 2; i++) x[i] = i;
    }
    r += (int)sizeof(x[0]);
    return r;
}
int main(int argc, char **argv) { return f(argc + 2); }
"""

# Misuse shapes of arrays and VLAs: rejected or accepted exactly as before.
ARRAY_MISUSE = (
    "{ int a[3]; a = g; }", "{ int a[3]; a++; }", "{ int a[3]; ++a; }",
    "{ int a[3]; a += 1; }", "{ int a[3]; a[0]++; r += a[0]; }",
    "{ int a[3]; int *q = &a; r += q != 0; }", "{ int a[3]; r += (int)sizeof a; }",
    "{ int a[n]; a = g; }", "{ int a[n]; a++; }", "{ int a[n]; ++a; }",
    "{ int a[n]; a += 1; }", "{ int a[n]; a[0]++; r += a[0]; }",
    "{ int a[n]; int (*q)[3] = &a; r += q != 0; }", "{ int a[n]; r += (int)sizeof a; }",
    "{ char a[] = \"abc\"; r += (int)sizeof a + a[1]; }", "{ char a[3] = \"abcd\"; r += a[1]; }",
    "{ int a[3] = {1, 2, 3, 4}; r += a[1]; }", "{ int a[2] = {1}; r += a[1]; }",
    "{ int a[n] = {1}; r += a[0]; }", "{ int a[3] = g; r += a[0]; }",
)
ARRAY_MISUSE_WRAPS = ("%s", "for (r = 0; r < 2; r++) { %s }", "goto l1; l1: { %s }")
ARRAY_MISUSE_PROGRAMS = tuple(
    ("misuse%d_%d" % (i, j),
     "int g;\nint f(int n)\n{\n    int r = 0;\n    %s\n    return r;\n}\n"
     "int main(int c, char **v) { return f(c + 2); }\n" % (wrap % body))
    for i, body in enumerate(ARRAY_MISUSE) for j, wrap in enumerate(ARRAY_MISUSE_WRAPS))
ARRAY_PROGRAMS = (("hide", ARRAY_HIDE), ("vla_hide", VLA_HIDE), ("rows", ARRAY_ROWS),
                  ("elements", ARRAY_ELEMENTS), ("uses", ARRAY_USES),
                  ("flow", ARRAY_FLOW), ("bug197", ARRAY_BUG197),
                  ("field", ARRAY_FIELD_COLLISION), ("merge", ARRAY_MERGE))
VCF_VOLATILE = """\
enum { en = 3 };
int sink;
struct S { int a; int b; } gs = { 1, 2 };
int ga[4] = { 1, 2, 3, 4 };
int *gp = &sink;
int f(int p, int argc)
{
    int r = 0, a = 5, ar[3], *q = &sink;
    struct S st;
    ar[0] = ar[1] = ar[2] = 1;
    st.a = 2; st.b = 3;
    { volatile int a = argc; a += 2; r += a; a++; r += a--; }
    { volatile int ar = argc; ar *= 3; r += ar; }
    { volatile int q = 7; q <<= 1; r += q; }
    { volatile int st = argc; r += st; }
    { volatile int p = argc; p -= 1; r += p; }
    { volatile int en = 9; r += en; en ^= 1; }
    { volatile int gs = 1, ga = 2, gp = 3; r += gs + ga + gp; }
    { volatile unsigned char c = 250; c += 10; r += c; }
    { volatile long l = argc; l += 70000L; r += (int)l; }
    { int *volatile pv = &a; r += *pv; pv = &r; r += *pv; }
    { const volatile int cv = 3; r += cv; }
    { int a = 1; { volatile int a = 2; r += a; } r += a; { volatile int a = 3; a++; r += a; } }
    return r + a + ar[1] + *q + st.b + en + p;
}
int main(int argc, char **argv) { return f(argc, argc + 1); }
"""

VCF_VOLATILE_FOR = """\
int sink;
volatile int vs;
int f(int n, int i)
{
    int t = 0;
    for (volatile int i = 0; i < n; i++) t += i;
    for (volatile int i = 0; i < n; i += 2) { t += i; { volatile int i = t; sink += i; } }
    for (volatile int i = n; i > 0; i--) { if (i == 2) continue; t -= i; if (t < -50) break; }
    for (volatile int i = 0, j = 4; i < j; ++i, --j) t += i * j;
    for (volatile int k = 0; k < 3; k++) for (volatile int i = 0; i < 2; i++) t += k + i;
    for (int i = 0; i < 2; i++) { volatile int i = 5; t += i; }
    return t + i;
}
int g(int n) { volatile int w = n; int c = 0; while (w > 0) { w -= 3; c++; } do { volatile int w = c; c += w; } while (c < 4); return c; }
int main(int argc, char **argv) { return f(argc + 3, 9) + g(argc + 9); }
"""

VCF_POINTER_VOLATILE = """\
int sink = 4;
int f(int argc)
{
    int r = 0, a = argc, b = 2;
    { int *volatile p = &a; r += *p; p = &b; r += *p; }
    { int *volatile p = &a; int *volatile q = &b; *p += *q; r += *p; }
    for (int *volatile p = &a; p != &a + 1; p++) r += *p;
    { char *volatile s = "abc"; r += *s; s++; r += *s; }
    return r + a + b;
}
int main(int argc, char **argv) { return f(argc); }
"""

# Every record here must stay unstamped: pointee-volatile, row pointer,
# function pointer, volatile aggregate and volatile array.
VCF_VOLATILE_EXCLUDED = """\
struct S { int a; int b; };
int sink = 3;
int cb(int *p) { return *p; }
int main(int argc, char **argv)
{
    int r = 0, a = 1, m[2][3];
    int (*row)[3] = m;
    m[0][1] = 4;
    { volatile int *vp = &a; r += *vp; }
    { volatile int *volatile vpv = &a; r += *vpv; }
    { int (*volatile rp)[3] = row; r += (*rp)[1]; }
    { int (*volatile fp)(int *) = cb; r += fp(&a); }
    { volatile int va[3]; va[0] = argc; r += va[0]; }
    { volatile int va2[2][2]; va2[1][1] = argc; r += va2[1][1]; }
    { volatile int *p = &sink; r += *p + a; }
    return r;
}
"""

VCF_CONST = """\
enum { en = 4 };
int sink;
int ga[8];
int f(int argc)
{
    int r = 0, a = 3, ar[4];
    ar[0] = 1;
    { const int a = 7; r += a; }
    { const int a = 2; int b[a + 1]; b[0] = argc; r += b[0] + a; }
    { const int en = 9; r += en; }
    { const int ar = 5; r += ar * argc; }
    { const int k = 3; switch (argc) { case 1: r += k; break; default: r -= k; } }
    { const int k = argc; r += k; }
    { const int k = 6; r += k * 2; }
    { const unsigned char uc = 200; r += uc + 100; }
    { const long cl = 100000L; r += (int)(cl / 7); }
    for (const int fi = 3; r < fi * 100; r += fi) ;
    { const int a = 1; { const int a = 2; r += a; } r += a; }
    { typedef const int CI; CI x = 8; r += x; }
    return r + a + ar[0] + en;
}
int main(int argc, char **argv) { return f(argc); }
"""

VCF_FLOAT = """\
enum { en = 2 };
float fs;
int sink;
int h(float x, int y) { return (int)x + y; }
float f(int p, float fp)
{
    int a = 3, r = 0;
    float b = 1.5f, ar[2];
    ar[0] = ar[1] = 1.0f;
    { float a = 2.5f; a += 1; a *= 2; fs = a; r += (int)a; }
    { float b = (float)p; b++; ++b; b--; r += (int)b; }
    { float p = 4.0f; p /= 3; r += (int)(p * 3); }
    { float fp = 2.0f; fs = fp; r += fp > 1.0f; r += fp == 2.0f; }
    { float en = 1.0f; en -= 0.25f; fs = en; }
    { float ar = 3.0f; r += h(ar, (int)ar) + h(ar * 2, 1); }
    { float t = a; t = -t; fs = t; r += (int)(t < 0.0f); }
    { float u = (float)(long)a; r += (int)u + sizeof(u); }
    { float v = 9.0f; int *ip = &a; r += *ip + (int)v; }
    { float x = 1.0f; { float x = 2.0f; fs += x; } fs += x; }
    for (float a = 0.0f; a < 3.0f; a += 1.0f) r += (int)a;
    for (float i = 0; i < 2; i++) { float i2 = i * 2; fs += i2; }
    return b + r + a + ar[0] + fp;
}
int main(int argc, char **argv) { return (int)f(argc, 2.0f); }
"""

VCF_FLOAT_LOOP_MERGE = """\
float fs;
int f(int n)
{
    float acc = 0.0f;
    int k;
    for (k = 0; k < n; k++) { float acc = (float)k; fs += acc; }
    return (int)(acc + fs);
}
int main(int argc, char **argv) { return f(argc + 3); }
"""

# Same spelling, different volatility/constness/type in sibling blocks.
VCF_MIXED_SPELLING = """\
int sink;
int f(int argc)
{
    int r = 0;
    { volatile int v = argc; r += v; }
    { const int v = 5; r += v; }
    { float v = 1.5f; r += (int)v; }
    { int v = 3; r += v; }
    { volatile int v = 2; { const int v = 4; r += v; } r += v; { float v = 0.5f; r += (int)(v * 8); } }
    for (volatile int v = 0; v < 2; v++) { const int w = v; r += w; }
    for (const int v = 2; r < 100; r += v) ;
    for (float v = 0; v < 2; v += 1) r += (int)v;
    return r;
}
int main(int argc, char **argv) { return f(argc); }
"""

VCF_FLOW = """\
int sink;
float fs;
int f(int n)
{
    int r = 0;
    switch (n) {
    case 0: { volatile int v = 1; r += v; } break;
    case 1: { float v = 2.0f; r += (int)v; } /* fall through */
    case 2: { const int v = 3; r += v; } break;
    default: { volatile int v = n; r += v; goto out; }
    }
    { volatile int w = 4; r += w;
back:
      w--; r += w; if (w > 2) goto back; }
    for (int i = 0; i < 4; i++) {
        float fv = (float)i;
        volatile int c = i;
        if (c == 1) continue;
        if (c == 3) break;
        r += (int)fv + c;
    }
out:
    { float v = 1.0f; volatile int u = 2; r += (int)v + u; }
    return r;
}
int main(int argc, char **argv) { return f(argc - 1) + f(argc) + f(argc + 5); }
"""

VCF_FIELD = """\
struct S { int v; float f; int c; };
int f(int argc)
{
    struct S s, *p = &s;
    int r = 0;
    s.v = argc; s.f = 1.5f; s.c = 3;
    { volatile int v = 2; r += s.v + p->v + v; }
    { float f = 2.5f; r += (int)(s.f + p->f + f); }
    { const int c = 5; r += s.c + p->c + c; }
    for (volatile int v = 0; v < 2; v++) r += p->v;
    return r;
}
int main(int argc, char **argv) { return f(argc); }
"""

# Hidden-outer shapes: the build still sees the hidden symbol, so the
# record is withheld (guard) and M1 names it.
VCF_GUARD = """\
int sink;
int gv = 7;
float gf = 1.5f;
const int gc = 6;
typedef volatile int V;
typedef const int C;
int f(int p, float fp)
{
    static int s = 4;
    static float sf = 2.0f;
    int r = 0;
    { volatile int p = 3; p++; r += p; }
    { float fp = 4.0f; fp += 1; r += (int)fp; }
    { const int p = 2; r += p; }
    { volatile int gv = 1; gv++; r += gv; }
    { float gf = 3.0f; gf *= 2; r += (int)gf; }
    { const int gc = 5; r += gc; }
    { volatile int s = 6; s += 2; r += s; }
    { float sf = 8.0f; r += (int)sf; }
    { V x = 3; x++; r += x; }
    { C y = 4; r += y; }
    { V gv = 9; r += gv; }
    { const volatile int cv = 5; r += cv; }
    { const volatile int p = 5; r += p; }
    for (volatile int p = 0; p < 2; ++p) r += p;
    for (float fp = 0; fp < 2; fp += 1) r += (int)fp;
    for (const int gc = 1; r < 50; r += gc) ;
    return r + p + (int)fp + s + (int)sf;
}
int g(int p)
{
    int a = 1;
    { volatile int a = 2; { int a = 3; r_dummy: a++; sink += a; } sink += a; }
    { int a = 4; { volatile int a = 5; sink += a; } sink += a; }
    return a + p;
}
int main(int argc, char **argv) { return f(argc, 1.0f) + g(argc) + gv + (int)gf + gc; }
"""

VCF_UNREACHABLE = """\
volatile int vsink;
float fsink;
int isink;
int n1(int g)
{
    if (0) { float d = 0.0f; if (0.001f / d) return 2; }
    return g;
}
int n2(int g)
{
    while (0) { float d = 1.5f; fsink = d + g; { float d = 2.5f; d += 1; fsink = d; } }
    return g;
}
int n3(int g)
{
    return g;
    { float d = 3.0f; volatile int v = 4; const int c = 5; fsink = d; vsink = v + c; }
}
int n4(int g)
{
    goto done;
    { float d = 3.0f; for (float e = 0; e < 2; e += 1) fsink += e + d;
      for (volatile int i = 0; i < g; ++i) vsink += i; }
done:
    return g;
}
int n5(int g)
{
    if (1) { float d = 1.0f; fsink = d; }
    else { float d = 2.0f; volatile int v = 3; fsink = d + v; isink = (int)d; }
    do { float d = 5.0f; fsink = d; } while (0);
    return g;
}
int main(int argc, char **argv) { return n1(argc) + n2(argc) + n3(argc) + n4(argc) + n5(argc); }
"""

VCF_INVALID = (
    ("const_assign", "int main(void) { { const int c = 1; c = 2; return c; } }\n"),
    ("const_incr", "int main(void) { { const int c = 1; c++; return c; } }\n"),
    ("volatile_cast", "int main(void) { { volatile int v = 1; v = (float)v; return v; } }\n"),
    ("float_mod", "int main(void) { { float f = 1.0f; f %= 2; return (int)f; } }\n"),
    ("float_shift", "int main(void) { { float f = 1.0f; return (int)(f << 1); } }\n"),
    ("redecl_vol", "int main(void) { int a = 1; volatile int a = 2; return a; }\n"),
    ("redecl_static", "int main(void) { static int a = 1; int a = 2; return a; }\n"),
    ("const_for_assign", "int main(void) { for (const int i = 0; i < 2; i++) ; return 0; }\n"),
    ("undeclared_after_block", "int main(void) { { volatile int v = 1; } return v; }\n"),
)
VCF_PROGRAMS = (("volatile", VCF_VOLATILE), ("volatile_for", VCF_VOLATILE_FOR),
                ("pointer_volatile", VCF_POINTER_VOLATILE), ("const", VCF_CONST),
                ("float", VCF_FLOAT), ("float_merge", VCF_FLOAT_LOOP_MERGE),
                ("mixed", VCF_MIXED_SPELLING), ("flow", VCF_FLOW), ("field", VCF_FIELD),
                ("guard", VCF_GUARD), ("unreachable", VCF_UNREACHABLE),
                ("excluded", VCF_VOLATILE_EXCLUDED))
PARENT = ROOT / "build" / "dcc-parent"


def compile_source(source, flags=(), audit=False, compiler=DCC, extra_env=None):
    env = {k: v for k, v in os.environ.items()
           if k not in ("DCC_BIND_AUDIT", "DCC_BIND_STATS", "DCC_MIR_REPORT")}
    env["DCC_BIND_STATS"] = "1"
    if audit:
        env["DCC_BIND_AUDIT"] = "1"
    env.update(extra_env or {})
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as work:
        path = Path(work) / "t.c"
        path.write_text(source)
        done = subprocess.run(
            [str(compiler), str(path), "-o", str(Path(work) / "t.mac"), *flags],
            env=env, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, check=False)
        out = Path(work) / "t.mac"
        text = out.read_text(errors="replace") if out.exists() else ""
        # Debug directives quote Windows paths with escaped backslashes.
        text = text.replace(work.replace("\\", "\\\\"), "W").replace(work, "W")
        done.mac = text.split("\n", 1)[-1]
        return done


def counter(done, key):
    return sum(int(v) for v in re.findall(r"\b%s=(\d+)" % re.escape(key), done.stderr))


def merge_sites(done):
    """The merges the identity pass stamped plus those left to the M1 objmerge branch."""
    m1 = sum(int(v) for v in re.findall(
        r"\bM1\.rewrite_site\.[a-z_.]*objmerge[a-z_.]*=(\d+)", done.stderr))
    return counter(done, "OM.id_stamped") + m1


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
        self.assertEqual(counter(done, "M1.rewrite.volatile"), 0)
        self.assertGreater(counter(done, "S2e5.id_insns_volatile"), 0)

    def test_excluded_declarations_carry_no_identity(self):
        done = compile_source(EXCLUDED_SHAPES, audit=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        # Only the volatile, folded-constant and static locals carry an
        # identity; the struct (declared with its own tag, a span the bind
        # gives up on) stays name-keyed.
        self.assertGreater(counter(done, "S2e5.id_insns_volatile"), 0)
        self.assertGreater(counter(done, "S2e7.id_insns_static"), 0)
        self.assertEqual(counter(done, "S2c2.id_insns"),
                         counter(done, "S2e5.id_insns_volatile") +
                         counter(done, "S2e5.id_insns_const") +
                         counter(done, "S2e7.id_insns_static"))
        self.assertEqual(counter(done, "M1.rewrite.static"), 0)
        self.assertGreater(counter(done, "M1.rewrite.struct"), 0)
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
                        "M1.rewrite.pointer.pointee_volatile"):
                self.assertGreater(counter(done, key), 0, (key, flags))
            # `int *volatile pv` (the pointer itself volatile) is stamped.
            self.assertEqual(counter(done, "M1.rewrite.volatile"), 0, flags)
            self.assertGreater(counter(done, "S2e5.id_insns_volatile"), 0, flags)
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


class ArrayVlaIdentity(unittest.TestCase):
    OBJMERGE = ("M1.rewrite_site.array.objmerge.name", "M1.rewrite_site.vla.objmerge.name")

    def audited(self, source, flags):
        done = compile_source(source, flags, audit=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertNotIn("identity pass and M1", done.stderr)
        return done

    @staticmethod
    def diagnostics(done):
        return re.sub(r"\S*/t\.c", "t.c", "".join(
            line + "\n" for line in done.stderr.splitlines() if not line.startswith("; BIND-STATS")))

    def test_array_and_vla_locals_carry_identity_and_agree_with_m1(self):
        for name, source in ARRAY_PROGRAMS:
            with self.subTest(name):
                for flags in FLAGS:
                    done = self.audited(source, flags)
                    self.assertGreater(counter(done, "S2e4.id_insns_array") +
                                       counter(done, "S2e4.id_insns_vla"), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)
                    for key in ("M1.rewrite_site.array.load.name",
                                "M1.rewrite_site.vla.load.name",
                                "M1.rewrite_site.array.vlasize.name",
                                "M1.rewrite_site.vla.vlasize.name"):
                        self.assertEqual(counter(done, key), 0, (key, flags))

    def test_both_families_are_counted_apart(self):
        done = self.audited(ARRAY_HIDE, ())
        self.assertGreater(counter(done, "S2e4.id_insns_array"), 0)
        self.assertEqual(counter(done, "S2e4.id_insns_vla"), 0)
        done = self.audited(VLA_HIDE, ())
        self.assertGreater(counter(done, "S2e4.id_insns_vla"), 0)
        self.assertEqual(counter(done, "S2e4.id_insns_array"), 0)
        done = self.audited(ARRAY_ROWS, ())
        self.assertGreater(counter(done, "S2e4.id_insns_array"), 0)
        self.assertGreater(counter(done, "S2e4.id_insns_vla"), 0)

    def test_output_is_independent_of_the_audit(self):
        helper = BindIdTests()
        for name, source in ARRAY_PROGRAMS + (("excluded", ARRAY_EXCLUDED),
                                              ("symname", ARRAY_SYMNAME)):
            with self.subTest(name):
                helper.identical(source)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_output_matches_the_parent_compiler(self):
        for name, source in ARRAY_PROGRAMS + (("excluded", ARRAY_EXCLUDED),
                                              ("symname", ARRAY_SYMNAME)):
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    audited = compile_source(source, flags, audit=True)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)
                    self.assertEqual(audited.mac, old.mac, flags)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))
                    # Every merge the parent sent to the M1 objmerge branch is stamped or still there.
                    self.assertEqual(merge_sites(new), merge_sites(old), flags)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_misuse_shapes_match_the_parent_compiler(self):
        for name, source in ARRAY_MISUSE_PROGRAMS:
            with self.subTest(name):
                for flags in ((), ("-fno-narrow",)):
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags, audit=True)
                    self.assertNotIn("internal error", new.stderr)
                    self.assertNotIn("bind audit", new.stderr)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_known_bug_fixtures_keep_the_parents_output(self):
        for name in ("bug197.c", "bug198.c", "bug199.c"):
            path = ROOT / "tests" / "known-bugs" / name
            if not path.exists():
                continue
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(path.read_text(), flags, compiler=PARENT)
                    new = compile_source(path.read_text(), flags, audit=True)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))

    def test_field_name_collisions_stay_name_keyed(self):
        # `a->a`, `a[i].a`: a member operand spelled like the hiding array is
        # still matched by name; it is the S2e2x1 field-operand collision.
        for flags in FLAGS:
            done = self.audited(ARRAY_FIELD_COLLISION, flags)
            self.assertGreater(counter(done, "M1.rewrite_site.array.memberaddr.name"), 0, flags)
            self.assertGreater(counter(done, "M1.rewrite.array") +
                               counter(done, "M1.rewrite.vla"), 0, flags)

    def test_sizeof_of_a_symbol_name_stays_name_keyed(self):
        # The whole-VLA and index-root `sizeof` forms carry the frozen
        # symbol's spelling, so a hiding inner declaration renames them.
        done = self.audited(ARRAY_SYMNAME, ())
        self.assertGreater(counter(done, "S2e4.vlasize_symname"), 0)
        self.assertGreater(counter(done, "S2e4.vlasize_root_symname"), 0)
        self.assertGreater(counter(done, "M1.rewrite_note.vlasize_symname.array"), 0)

    def test_excluded_families_stay_name_keyed(self):
        for flags in FLAGS:
            done = self.audited(ARRAY_EXCLUDED, flags)
            self.assertEqual(counter(done, "S2e4.id_insns_array"), 2, flags)   # plain[] only
            for key in ("M1.rewrite.array.volatile", "M1.rewrite.array.funcptr",
                        "M1.rewrite.pointer.row"):
                self.assertGreater(counter(done, key), 0, (key, flags))
            self.assertGreater(counter(done, "S2e7.id_insns_static_agg"), 0, flags)
            self.assertEqual(counter(done, "M1.rewrite.static"), 0, flags)

    def test_census_sub_keys_partition_each_kind(self):
        for source in (ARRAY_EXCLUDED, ARRAY_FIELD_COLLISION):
            done = compile_source(source)
            self.assertEqual(done.returncode, 0, done.stderr)
            array = sum(counter(done, "M1.rewrite.array." + sub) for sub in (
                "data", "multi", "struct", "float", "array_of", "volatile", "funcptr"))
            vla = sum(counter(done, "M1.rewrite.vla." + sub) for sub in ("plain", "rowstride"))
            self.assertEqual(counter(done, "M1.rewrite.array"), array)
            self.assertEqual(counter(done, "M1.rewrite.vla"), vla)
            self.assertGreater(array + vla, 0)

    def test_hidden_outer_loop_object_is_retargeted_by_declaration_id(self):
        done = self.audited(ARRAY_MERGE, ())
        self.assertGreater(counter(done, "S2e4.id_insns_vla"), 0)
        self.assertGreater(counter(done, "OM.id_stamped.vla.B"), 0)
        self.assertEqual(counter(done, "M1.rewrite_site.vla.objmerge.name"), 0)


class VolatileConstFloatIdentity(unittest.TestCase):
    KINDS = ("volatile", "const", "float")
    OBJMERGE = tuple("M1.rewrite_site.%s.objmerge.name" % kind for kind in KINDS)
    STAMPED = tuple("S2e5.id_insns_" + kind for kind in KINDS)
    # Programs whose declarations never hide a symbol the build still sees.
    UNGUARDED = ("volatile", "const", "float_merge", "mixed", "flow", "unreachable")

    def audited(self, source, flags, extra_env=None):
        done = compile_source(source, flags, audit=True, extra_env=extra_env)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertNotIn("identity pass and M1", done.stderr)
        return done

    @staticmethod
    def diagnostics(done):
        return re.sub(r"\S*/t\.c", "t.c", "".join(
            line + "\n" for line in done.stderr.splitlines() if not line.startswith("; BIND-STATS")))

    def stamped(self, done):
        return sum(counter(done, key) for key in self.STAMPED)

    def test_locals_carry_identity_and_agree_with_m1(self):
        for name, source in VCF_PROGRAMS:
            if name == "excluded":
                continue
            with self.subTest(name):
                for flags in FLAGS:
                    done = self.audited(source, flags)
                    self.assertGreater(self.stamped(done), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)
                    if name in self.UNGUARDED:
                        for kind in self.KINDS:
                            self.assertEqual(
                                counter(done, "M1.rewrite_site.%s.load.name" % kind), 0, (kind, flags))

    def test_three_families_are_counted_apart(self):
        done = self.audited(VCF_MIXED_SPELLING, ())
        for key in self.STAMPED:
            self.assertGreater(counter(done, key), 0, key)
        self.assertGreaterEqual(counter(done, "S2c2.id_insns"), self.stamped(done))
        for source, only in ((VCF_POINTER_VOLATILE, "volatile"), (VCF_CONST, "const"),
                             (VCF_FLOAT_LOOP_MERGE, "float")):
            done = self.audited(source, ())
            for kind in self.KINDS:
                have = counter(done, "S2e5.id_insns_" + kind)
                self.assertEqual(have > 0, kind == only, (kind, only))

    def test_pointer_that_is_itself_volatile_is_stamped_but_pointee_volatile_is_not(self):
        for flags in FLAGS:
            done = self.audited(VCF_POINTER_VOLATILE, flags)
            self.assertGreater(counter(done, "S2e5.id_insns_volatile"), 0, flags)
            self.assertEqual(counter(done, "M1.rewrite.volatile"), 0, flags)
            done = self.audited(VCF_VOLATILE_EXCLUDED, flags)
            self.assertEqual(counter(done, "S2e5.id_insns_volatile"), 0, flags)
            self.assertEqual(self.stamped(done), 0, flags)
            self.assertEqual(counter(done, "S2c2.id_insns"), 0, flags)
            for key in ("M1.rewrite.pointer.pointee_volatile", "M1.rewrite.volatile.pointer",
                        "M1.rewrite.volatile.funcptr"):
                self.assertGreater(counter(done, key), 0, (key, flags))

    def test_visible_symbol_guard_withholds_the_record(self):
        for flags in FLAGS:
            done = self.audited(VCF_GUARD, flags)
            for kind in self.KINDS:
                self.assertGreater(counter(done, "S2e5.guard_visible." + kind), 0, (kind, flags))
                self.assertGreater(counter(done, "M1.rewrite." + kind), 0, (kind, flags))
            self.assertGreater(self.stamped(done), 0, flags)
        done = self.audited(VCF_VOLATILE_FOR, ())
        self.assertGreater(counter(done, "S2e5.guard_visible.volatile"), 0)
        self.assertGreater(counter(done, "S2e5.id_insns_volatile"), 0)

    def test_unreachable_declarations_keep_their_names_in_the_reports(self):
        # A pruned NOP keeps the replaced instruction's name and the MIR
        # reports print it: a `#d<id>` must never reach them.
        for flags in ((), ("-g",), ("-fno-narrow",)):
            done = self.audited(VCF_UNREACHABLE, flags, {"DCC_MIR_REPORT": "1"})
            self.assertIsNone(re.search(r"#d\d", done.stderr + done.mac), flags)
            self.assertGreater(counter(done, "S2e5.id_insns_float"), 0, flags)

    def test_output_is_independent_of_the_audit(self):
        helper = BindIdTests()
        for name, source in VCF_PROGRAMS:
            with self.subTest(name):
                helper.identical(source)

    def test_census_sub_keys_partition_the_volatile_residue(self):
        for source in (VCF_VOLATILE_EXCLUDED, VCF_FIELD):
            done = compile_source(source)
            self.assertEqual(done.returncode, 0, done.stderr)
            total = counter(done, "M1.rewrite.volatile")
            parts = sum(counter(done, "M1.rewrite.volatile." + sub)
                        for sub in ("data", "pointer", "struct", "funcptr", "row"))
            self.assertGreater(total, 0)
            self.assertEqual(total, parts)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_output_matches_the_parent_compiler(self):
        for name, source in VCF_PROGRAMS + VCF_INVALID:
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    audited = compile_source(source, flags, audit=True)
                    self.assertNotIn("internal error", audited.stderr)
                    self.assertNotIn("bind audit", audited.stderr)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)
                    self.assertEqual(audited.mac, old.mac, flags)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))
                    self.assertEqual(self.diagnostics(audited), self.diagnostics(old))
                    # Every merge the parent sent to the M1 objmerge branch is stamped or still there.
                    self.assertEqual(merge_sites(new), merge_sites(old), flags)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_reports_match_the_parent_compiler(self):
        env = {"DCC_MIR_REPORT": "1"}
        for name, source in VCF_PROGRAMS:
            with self.subTest(name):
                old = compile_source(source, (), compiler=PARENT, extra_env=env)
                new = compile_source(source, (), audit=True, extra_env=env)
                self.assertEqual(self.diagnostics(new), self.diagnostics(old))
                self.assertEqual(new.mac, old.mac)


STRUCT_DECLS = """\
struct P { int x; int y; };
struct Q { struct P in; int arr[3]; int *p; };
union U { int i; char c[2]; };
struct B { unsigned a : 3; unsigned b : 5; int c; };
int gsink;
struct P mk(int a) { struct P r; r.x = a; r.y = a + 1; return r; }
int take(struct P p) { return p.x + p.y; }
"""

STRUCT_BASIC = STRUCT_DECLS + """\
int main(int argc, char **argv)
{
    int r = 0, x = 1, arr[2];
    int *p = &x;
    struct P outer;
    arr[0] = 1; arr[1] = 2; outer.x = 7; outer.y = 8;
    { struct P x; x.y = argc; r += x.y; }
    { struct P p; p = mk(argc); r += p.x; r += take(p); }
    { struct P arr; arr.x = 3; arr.y = 4; r += arr.x + sizeof arr; }
    { struct Q outer; outer.in.x = 1; outer.arr[2] = 5; outer.p = &x; r += outer.in.x + outer.arr[2] + *outer.p; }
    { struct P s, t, *q; s.x = argc; s.y = 1; t = s; q = &s; r += t.x + q->y + (&s)->x + (*&s).y + sizeof s + sizeof(struct P); }
    { union U u; u.i = 0x1234; r += u.c[0] + u.c[1]; }
    { struct B bf; bf.a = 5; bf.b = 17; bf.c = 9; r += bf.a + bf.b + bf.c; }
    { struct P a, b; a.x = 1; a.y = 2; b = a; if (argc) b = outer; r += b.x; }
    { struct P s; s.x = 1; s.y = 2; { struct P s; s.x = 3; s.y = 4; r += s.x; } r += s.y; }
    { struct P p; int *k = &r; p.x = 1; *k += p.x; }
    p = &r;
    return r + *p;
}
"""

STRUCT_ENUM_PARAM = STRUCT_DECLS + """\
enum { E = 3, F };
int g1(struct P s, int n)
{
    int r = n;
    { struct P s; s.x = E; s.y = F; r += s.x + s.y; }
    { struct P E; E.x = 5; E.y = 6; r += E.x + E.y; }
    return r + s.x;
}
int g2(int a)
{
    struct P s;
    int r = a;
    s.x = 1; s.y = 2;
    { struct P s; s.x = 3; s.y = 4; r += s.x + s.y; }
    { struct Q t; t.in = s; r += t.in.x; }
    return r + s.y;
}
int main(int argc, char **argv) { struct P z; z.x = 1; z.y = 2; return g1(z, argc) + g2(argc); }
"""

STRUCT_FOR_INIT = STRUCT_DECLS + """\
int main(int argc, char **argv)
{
    int r = 0, i;
    for (struct P s = { 1, 2 }; s.x < 4; s.x++) r += s.y;
    for (struct P s = { 3, 4 }; s.x < 5; s.x++) { struct P t; t = s; r += t.y; }
    for (i = 0; i < 2; i++) for (union U u = { 7 }; u.i < 9; u.i++) r += u.c[0];
    { struct P s; s.x = argc; r += s.x; }
    for (struct P s = mk(argc); s.x < 4; s.x++) { for (struct P s = { 5, 6 }; s.x < 7; s.x++) r += s.y; r += s.x; }
    return r;
}
"""

STRUCT_GUARD = STRUCT_DECLS + """\
int h1(struct P s) { int r = 0; for (struct P s = { 1, 2 }; s.x < 3; s.x++) r += s.y; return r + s.x; }
int h2(int a)
{
    struct P s;
    s.x = a; s.y = 1;
    { struct P s; s.x = 2; s.y = 3; a += s.x + s.y; }
    return a + s.y;
}
int h3(int a) { static struct P st; { struct P st; st.x = a; st.y = a; a += st.x; } return a + st.y; }
int h4(int a) { { struct P gp; gp.x = a; gsink += gp.x; } return a; }
int main(int argc, char **argv) { struct P z; z.x = 1; z.y = 2; return h1(z) + h2(argc) + h3(argc) + h4(argc); }
"""

STRUCT_TAGS = """\
struct T { int a; };
struct FW;
struct FW *gfw;
struct FW { int q; };
int main(int argc, char **argv)
{
    int r = argc;
    { struct T { int a; int b; } t; t.a = 1; t.b = 2; r += t.a + t.b + sizeof t; }
    { struct T u; u.a = 3; r += u.a; }
    { struct T { long z; }; struct T v; v.z = 5; r += (int)v.z; }
    { struct FW f; struct FW *fp = &f; f.q = 4; r += fp->q; }
    { typedef struct { int m; } TM; TM t; t.m = 6; r += t.m; }
    { struct { int a; union { int i; char c; } u; } an; an.a = 1; an.u.i = 2; r += an.u.c; }
    { struct T { int a; int b; int c; } t; struct T q; q.c = 2; t.a = 1; r += t.a + q.c; }
    return r;
}
"""

STRUCT_FLOW = STRUCT_DECLS + """\
int fl(int n)
{
    int r = 0;
    switch (n) {
    case 0: { struct P s; s.x = 1; s.y = 2; r += s.x; break; }
    case 1: { struct P s; s.x = 3; s.y = 4; r += s.x; }
    default: r++;
    }
    if (n) goto in;
    { struct P s; s.x = 5; r += s.x; in: r += 1; }
    n = 2;
again:
    { struct P s; s.x = n; s.y = 1; r += s.x; if (--n > 0) goto again; }
    while (r < 40) { struct P s; s.x = r; if (s.x & 1) { r += 3; continue; } r += s.x; if (r > 100) break; }
    return r;
}
int main(int argc, char **argv) { return fl(argc) + fl(0) + fl(1); }
"""

STRUCT_UNREACHABLE = STRUCT_DECLS + """\
int u1(int n)
{
    struct P t;
    t.x = n; t.y = 1;
    if (0) { struct P s; s = t; s.x = 2; n += s.x; }
    n += 0 ? take(t) : 1;
    while (0) { struct P s; s.x = 1; n += s.x; }
    return n + t.y;
}
int u2(int n)
{
    goto done;
    { struct P s; s.x = 3; s.y = 4; n += s.x; }
done:
    return n;
}
int u3(int n)
{
    return n;
    { struct P s; s.x = 3; n += s.y; }
}
int main(int argc, char **argv) { return u1(argc) + u2(argc) + u3(argc); }
"""

STRUCT_RESIDUE = STRUCT_DECLS + """\
struct P gar[2];
int main(int argc, char **argv)
{
    int r = 0;
    static struct P st;
    { struct P a; a.x = argc; a.y = 2; { struct P b = a; int y = a.x; int z[2]; struct P *q = &a; z[0] = a.x; z[1] = a.y; r += b.x + y + z[1] + q->y + sizeof a; } }
    { struct P sa[2]; sa[0].x = 1; sa[1].y = 2; r += sa[0].x + sa[1].y; }
    { struct P *pp = &st; pp->x = 4; r += st.x + pp->x; }
    { volatile struct P *vp = &gar[0]; r += vp->x; }
    { struct P (*fp)(int) = mk; r += fp(argc).x; }
    { struct P t; t = mk(argc); r += t.y; }
    return r;
}
"""

STRUCT_VOLATILE = STRUCT_DECLS + """\
struct VM { volatile int a; int b; };
typedef volatile struct P VS;
int main(int argc, char **argv)
{
    int r = 0;
    { volatile struct P vs; vs.x = argc; vs.y = 2; r += vs.x + vs.y; }
    { VS v; v.x = 1; v.y = 2; r += v.x; }
    { const volatile struct P cv = { 1, 2 }; r += cv.x + cv.y; }
    { volatile union U vu; vu.i = argc; r += vu.c[0]; }
    { struct VM vm; vm.a = 1; vm.b = 2; r += vm.a + vm.b; }
    { volatile struct P vs, *pv = &vs; vs.x = 3; vs.y = 4; r += pv->x + (*pv).y; r += take(vs); }
    { volatile struct P a; struct P b; a.x = 1; a.y = 2; b.x = a.x; b.y = a.y; a.x = b.y; r += a.x + sizeof a; }
    { struct P const *pc; volatile struct P vs; vs.x = 5; pc = (struct P const *)&vs; r += pc->x; }
    return r;
}
"""

STRUCT_FIELD = """\
struct F { int x; int y; struct F *next; };
int fc1(int x)
{
    int r = 0;
    { struct F s; s.x = x; s.y = s.x + 1; r += s.x + s.y; }
    { struct F s; struct F *p = &s; s.x = 1; s.y = 2; r += p->x + x; }
    { struct F x; x.x = 1; x.y = 2; r += x.x + x.y; }
    return r;
}
int fc2(int y, int x)
{
    int r = 0;
    { struct F s; int x2 = 4; s.x = y; s.y = x; r += s.x + s.y + x2; }
    { struct F s, *p = &s; int x = 3; s.x = x; s.y = y; r += p->x + p->y; }
    return r;
}
int main(int argc, char **argv) { return fc1(argc) + fc2(argc, 2); }
"""

STRUCT_PROGRAMS = (("basic", STRUCT_BASIC), ("enum_param", STRUCT_ENUM_PARAM),
                   ("for_init", STRUCT_FOR_INIT), ("guard", STRUCT_GUARD),
                   ("tags", STRUCT_TAGS), ("flow", STRUCT_FLOW),
                   ("unreachable", STRUCT_UNREACHABLE), ("residue", STRUCT_RESIDUE),
                   ("volatile", STRUCT_VOLATILE), ("field", STRUCT_FIELD))

STRUCT_INVALID = (
    ("member_of_int", "int main(void) { { int a = 1; return a.x; } }\n"),
    ("unknown_member", "struct P { int x; };\nint main(void) { { struct P s; s.x = 1; return s.z; } }\n"),
    ("struct_to_int", "struct P { int x; };\nint main(void) { { struct P s; int a; s.x = 1; a = s; return a; } }\n"),
    ("incomplete", "struct I;\nint main(void) { { struct I s; return 0; } }\n"),
    ("redecl_same_scope", "struct P { int x; };\nint main(void) { struct P a; int a; a = 1; return a; }\n"),
    ("redecl_nested", "struct P { int x; };\nint main(void) { { struct P a; int a; a = 1; return a; } }\n"),
    ("dot_on_pointer", "struct P { int x; };\nint main(void) { { struct P s, *p = &s; s.x = 1; return p.x; } }\n"),
    ("arrow_on_value", "struct P { int x; };\nint main(void) { { struct P s; s.x = 1; return s->x; } }\n"),
    ("after_block", "struct P { int x; };\nint main(void) { { struct P s; s.x = 1; } return s.x; }\n"),
    ("assign_mismatch", "struct P { int x; };\nstruct Q { int y; };\nint main(void) { { struct P s; struct Q t; t.y = 1; s = t; return s.x; } }\n"),
    ("struct_union_clash", "struct S { int a; };\nunion S { int a; };\nint main(void) { { struct S s; s.a = 1; return s.a; } }\n"),
)


class StructIdentity(unittest.TestCase):
    STRUCT_SITES = ("address.name", "load.name", "store.name", "unary.name",
                    "memberaddr.base_name", "vlasize.name")
    # What the declarations of each program leave on M1 for a reason other than the
    # predicate: an initializer-built identifier, a tag-defining span, a static.
    CLEAN = ("basic", "enum_param", "for_init", "guard", "flow", "unreachable", "volatile")

    def audited(self, source, flags=(), extra_env=None):
        done = compile_source(source, flags, audit=True, extra_env=extra_env)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertNotIn("identity pass and M1", done.stderr)
        self.assertNotIn("bind audit", done.stderr)
        return done

    @staticmethod
    def diagnostics(done):
        return re.sub(r"\S*/t\.c", "t.c", "".join(
            line + "\n" for line in done.stderr.splitlines() if not line.startswith("; BIND-STATS")))

    @staticmethod
    def stamped(done):
        return counter(done, "S2e6.id_insns_struct") + counter(done, "S2e6.id_insns_vstruct")

    def test_locals_carry_identity_and_agree_with_m1(self):
        for name, source in STRUCT_PROGRAMS:
            if name in ("tags", "residue", "field"):
                continue
            with self.subTest(name):
                for flags in FLAGS:
                    done = self.audited(source, flags)
                    self.assertGreater(self.stamped(done), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"),
                                     counter(done, "S2c2.id_insns"), flags)

    def test_stamped_struct_sites_leave_no_m1_rewrite(self):
        # `guard` keeps the struct hiding a symbol the build sees on M1 by design.
        for name in ("basic", "enum_param", "for_init", "flow", "unreachable"):
            with self.subTest(name):
                done = self.audited(dict(STRUCT_PROGRAMS)[name])
                for site in self.STRUCT_SITES:
                    self.assertEqual(counter(done, "M1.rewrite_site.struct." + site), 0, site)
                self.assertEqual(counter(done, "M1.rewrite.struct"), 0)
                self.assertEqual(counter(done, "M1.rewrite.volatile"), 0)

    def test_struct_and_volatile_struct_are_counted_apart(self):
        done = self.audited(STRUCT_BASIC)
        self.assertGreater(counter(done, "S2e6.id_insns_struct"), 0)
        self.assertEqual(counter(done, "S2e6.id_insns_vstruct"), 0)
        self.assertEqual(counter(done, "S2e6.id_decls_vstruct"), 0)
        done = self.audited(STRUCT_VOLATILE)
        self.assertGreater(counter(done, "S2e6.id_insns_vstruct"), 0)
        self.assertGreater(counter(done, "S2e6.id_decls_vstruct"), 0)
        # `struct VM` (volatile member, plain object) is a plain struct.
        self.assertGreater(counter(done, "S2e6.id_insns_struct"), 0)
        self.assertEqual(counter(done, "S2e5.id_insns_volatile"), 0)

    def test_volatile_struct_shapes_are_stamped_as_volatile_structs(self):
        shapes = (
            "volatile struct P vs; vs.x = 1; return vs.x;",
            "VS v; v.x = 1; return v.y;",
            "const volatile struct P cv = { 1, 2 }; return cv.x;",
            "volatile union U vu; vu.i = 1; return vu.c[0];",
        )
        for shape in shapes:
            source = STRUCT_DECLS + "typedef volatile struct P VS;\nint main(void) { { %s } }\n" % shape
            with self.subTest(shape):
                for flags in FLAGS:
                    done = self.audited(source, flags)
                    self.assertGreater(counter(done, "S2e6.id_insns_vstruct"), 0, flags)
                    self.assertEqual(counter(done, "S2e6.id_insns_struct"), 0, flags)
        done = self.audited(STRUCT_DECLS + "struct VM { volatile int a; int b; };\n"
                            "int main(void) { { struct VM m; m.a = 1; return m.b; } }\n")
        self.assertGreater(counter(done, "S2e6.id_insns_struct"), 0)
        self.assertEqual(counter(done, "S2e6.id_insns_vstruct"), 0)

    def test_pointer_to_volatile_struct_and_other_families_are_unchanged(self):
        done = self.audited(STRUCT_RESIDUE)
        for key in ("M1.rewrite.struct", "M1.rewrite.pointer.pointee_volatile"):
            self.assertGreater(counter(done, key), 0, key)
        self.assertEqual(counter(done, "S2e6.id_insns_vstruct"), 0)
        parent = PARENT
        if parent.exists():
            old = compile_source(STRUCT_RESIDUE, compiler=parent)
            for key in ("M1.rewrite.pointer", "M1.rewrite.pointer.struct", "M1.rewrite.static",
                        "M1.rewrite.array", "M1.rewrite.array.struct", "M1.rewrite.pointer.pointee_volatile"):
                self.assertEqual(counter(done, key), counter(old, key), key)

    def test_visible_symbol_guard_withholds_the_record(self):
        for flags in FLAGS:
            done = self.audited(STRUCT_GUARD, flags)
            self.assertGreater(counter(done, "S2e6.guard_visible.struct"), 0, flags)
            self.assertGreater(counter(done, "M1.rewrite.struct"), 0, flags)
        done = self.audited(STRUCT_DECLS + "int main(void)\n{\n    int r = 0;\n"
                            "    volatile struct P vs;\n    vs.x = 1;\n"
                            "    for (volatile struct P vs = { 1, 2 }; vs.x < 3; vs.x++) r += vs.y;\n"
                            "    return r + vs.x;\n}\n")
        self.assertGreater(counter(done, "S2e6.guard_visible.vstruct"), 0)

    def test_census_partitions_the_struct_population(self):
        for name in ("basic", "tags", "residue", "guard", "for_init", "volatile"):
            done = compile_source(dict(STRUCT_PROGRAMS)[name])
            self.assertEqual(done.returncode, 0, done.stderr)
            total = counter(done, "M1.rewrite.struct")
            eligible = counter(done, "M1.rewrite.struct.eligible")
            unbound = counter(done, "M1.rewrite.struct.flag_unbound")
            self.assertEqual(total, eligible + unbound, name)
            parts = sum(counter(done, "M1.rewrite_site.struct." + site) for site in self.STRUCT_SITES)
            self.assertEqual(total, parts, name)
            vtotal = counter(done, "M1.rewrite.volatile.struct")
            self.assertEqual(vtotal, counter(done, "M1.rewrite.volatile.struct.eligible") +
                             counter(done, "M1.rewrite.volatile.struct.flag_unbound"), name)

    def test_tag_defining_spans_and_typedefs_are_not_stamped(self):
        for flags in FLAGS:
            done = self.audited(STRUCT_TAGS, flags)
            self.assertGreater(counter(done, "M1.rewrite.struct.flag_unbound"), 0, flags)
            self.assertGreater(counter(done, "M1.rewrite.struct.anon"), 0, flags)
            self.assertGreater(counter(done, "S2e6.id_insns_struct"), 0, flags)   # `struct T u;`

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_output_matches_the_parent_compiler(self):
        for name, source in STRUCT_PROGRAMS + STRUCT_INVALID:
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    audited = compile_source(source, flags, audit=True)
                    self.assertNotIn("internal error", audited.stderr)
                    self.assertNotIn("bind audit", audited.stderr)
                    for got in (new, audited):
                        self.assertEqual(got.returncode, old.returncode, got.stderr)
                        self.assertEqual(got.mac, old.mac, flags)
                        self.assertEqual(self.diagnostics(got), self.diagnostics(old))
                        self.assertEqual(got.stdout, old.stdout)
                    for key in ("M1.rewrite_site.struct.objmerge.name", "M1.rewrite_site.scalar.objmerge.name",
                                "M1.rewrite_site.slice.objmerge.name"):
                        self.assertEqual(counter(new, key), counter(old, key), (key, flags))

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_reports_match_the_parent_and_carry_no_placeholder(self):
        env = {"DCC_MIR_REPORT": "1", "DCC_MIR_OBJECT_REPORT": "1", "DCC_MIR_SLOT_REPORT": "1",
               "DCC_MIR_MACHINE_REPORT": "1"}
        for name, source in STRUCT_PROGRAMS:
            with self.subTest(name):
                for flags in ((), ("-g",), ("-fno-narrow",)):
                    old = compile_source(source, flags, compiler=PARENT, extra_env=env)
                    new = compile_source(source, flags, audit=True, extra_env=env)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))
                    self.assertEqual(new.mac, old.mac)
                    self.assertIsNone(re.search(r"#d\d", new.stderr + new.stdout + new.mac), flags)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_field_name_collisions_and_the_bug194_fixture_keep_the_parents_output(self):
        fixture = (ROOT / "tests" / "known-bugs" / "bug194.c").read_text()
        for source in (STRUCT_FIELD, fixture):
            for flags in FLAGS:
                old = compile_source(source, flags, compiler=PARENT)
                new = compile_source(source, flags, audit=True)
                self.assertEqual(new.returncode, old.returncode, new.stderr)
                self.assertEqual(new.mac, old.mac, flags)
                self.assertEqual(self.diagnostics(new), self.diagnostics(old))
        done = compile_source(fixture)
        self.assertEqual(done.returncode, 1)
        self.assertIn("dcc: fatal: MIR emission is required", done.stderr)

    def test_unreachable_struct_stores_keep_their_names_in_the_reports(self):
        for flags in ((), ("-g",), ("-fno-narrow",)):
            done = self.audited(STRUCT_UNREACHABLE, flags, {"DCC_MIR_REPORT": "1"})
            self.assertIsNone(re.search(r"#d\d", done.stderr + done.mac), flags)
            self.assertGreater(counter(done, "S2e6.id_insns_struct"), 0, flags)

    def test_output_is_independent_of_the_audit(self):
        helper = BindIdTests()
        for name, source in STRUCT_PROGRAMS:
            with self.subTest(name):
                helper.identical(source)


STATIC_DECLS = """\
struct P { int x; int y; };
union U { int i; char c[2]; };
int g;
int twice(int v) { return v + v; }
"""

STATIC_SIBLINGS = STATIC_DECLS + """\
static int siblings(int n)
{
    int r = 0;
    if (n) { static int a = 1; a += n; r += a; }
    if (n > 1) { static int a = 10; a += n; r += a; }
    { static int a; a = r; r += a; }
    return r;
}
static int hides(int p)
{
    int a = 5;
    int r = 0;
    static int t = 1;
    {
        static int a = 7;
        static int p2 = 3;
        { static int p = 4; r += p + a; a++; }
        { static int g = 9; r += g; }
        { static int t = 2; r += t; }
        r += a + p2;
    }
    return r + a + p + g + t;
}
static int flow(int n)
{
    int r = 0;
    switch (n) {
    case 0:
        { static int s = 1; r += s; s++; }
        break;
    case 1:
    again:
        { static int t = 2; r += t; t += r; }
        if (r < 4) goto again;
        break;
    default:
        break;
    }
    return r;
    { static int dead = 3; r = dead; }
}
int main(void) { return siblings(2) + hides(1) + flow(1); }
"""

STATIC_AGGREGATES = STATIC_DECLS + """\
static int aggs(int n)
{
    int r = 0;
    {
        static int arr[] = { 1, 2, 3 };
        static struct P s = { 4, 5 };
        static union U u;
        static int *ptr = &g;
        static int *tab[2];
        arr[n & 1] += s.x;
        u.i = n;
        r += arr[2] + s.y + u.c[0] + (int)sizeof arr + (int)sizeof(arr[0]);
        *ptr = r;
        tab[0] = ptr;
        r += *tab[0];
    }
    return r;
}
int main(void) { return aggs(1); }
"""

STATIC_QUALIFIED = STATIC_DECLS + """\
static int quals(int n)
{
    int r = 0;
    for (n = 0; n < 2; n++) {
        static volatile int v = 1;
        static const int c = 5;
        static float f = 1.5f;
        static volatile int va[2];
        volatile int *q = &v;
        v = v + c;
        va[1] = v;
        r += v + va[1] + (int)f + *q;
        f += 1;
    }
    return r;
}
int main(void) { return quals(0); }
"""

STATIC_FUNCPTR = STATIC_DECLS + """\
static int fp(int n)
{
    int r = 0;
    {
        static int (*f)(int) = twice;
        static int (*tab[2])(int);
        tab[0] = f;
        r += f(n) + tab[0](1);
    }
    return r;
}
int main(void) { return fp(2); }
"""

STATIC_FIELD = STATIC_DECLS + """\
static int field(int n)
{
    {
        static int x;
        struct P t;
        t.x = n;
        x = t.x;
        return x + t.x;
    }
}
int main(void) { return field(1); }
"""


def static_names(length):
    # An outer local of the same spelling keeps the parent from rejecting a name
    # of 32 or more characters (BUG-207).
    name = "s" * (length - 1) + "1"
    return STATIC_DECLS + (
        "static int longname(int n)\n{\n    int r = 0;\n    int %s = 100;\n    {\n"
        "        static int %s = 3;\n        %s += n;\n        r += %s;\n    }\n    return r + %s;\n}\n"
        "int main(void) { return longname(1); }\n" % ((name,) * 5))


def static_many(count):
    decls = "".join("        static int s%d = %d;\n" % (i, i) for i in range(count))
    uses = "".join("        r += s%d++;\n" % i for i in range(count))
    return "int main(void)\n{\n    int r = 0;\n    {\n%s%s    }\n    return r;\n}\n" % (decls, uses)


STATIC_PROGRAMS = (("siblings", STATIC_SIBLINGS), ("aggregates", STATIC_AGGREGATES),
                   ("qualified", STATIC_QUALIFIED), ("funcptr", STATIC_FUNCPTR),
                   ("field", STATIC_FIELD), ("many", static_many(130)),
                   ("name40", static_names(40)), ("name58", static_names(58)),
                   ("name62", static_names(62)))
STATIC_INVALID = (
    ("redecl_static", "int main(void) { { static int a = 1; int a = 2; return a; } }\n"),
    ("redecl_after", "int main(void) { { int a = 1; static int a = 2; return a; } }\n"),
    ("twice", "int main(void) { { static int a; static int a; return a; } }\n"),
    ("const_assign", "int main(void) { { static const int c = 1; c = 2; return c; } }\n"),
    ("too_long", static_names(64)),
)


class StaticIdentity(unittest.TestCase):
    STATIC_SITES = ("load.name", "store.name", "address.name", "unary.name", "memberaddr.base_name")
    CLEAN = ("siblings", "aggregates", "qualified", "many", "name40")

    def audited(self, source, flags=(), extra_env=None):
        done = compile_source(source, flags, audit=True, extra_env=extra_env)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertNotIn("identity pass and M1", done.stderr)
        self.assertNotIn("bind audit", done.stderr)
        return done

    @staticmethod
    def diagnostics(done):
        return re.sub(r"\S*/t\.c", "t.c", "".join(
            line + "\n" for line in done.stderr.splitlines() if not line.startswith("; BIND-STATS")))

    def test_statics_carry_identity_and_agree_with_m1(self):
        for name in self.CLEAN:
            with self.subTest(name):
                for flags in FLAGS:
                    done = self.audited(dict(STATIC_PROGRAMS)[name], flags)
                    self.assertGreater(counter(done, "S2e7.id_insns_static"), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"), counter(done, "S2c2.id_insns"), flags)
                    self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0)
                    self.assertEqual(counter(done, "S2c2.double_publish"), 0)

    def test_every_published_static_is_linked_to_its_alias_note(self):
        for name, source in STATIC_PROGRAMS:
            if name in ("name58", "name62"):
                continue
            with self.subTest(name):
                done = self.audited(source)
                published = counter(done, "S2e7.static_published")
                self.assertGreater(published, 0)
                self.assertEqual(counter(done, "S2e7.static_linked"), published)
                for key in ("S2e7.static_unlinked", "S2e7.static_link_name_mismatch",
                            "S2e7.static_publish_skipped", "S2e7.static_note_unpublished"):
                    self.assertEqual(counter(done, key), 0, key)

    def test_stamped_statics_leave_no_m1_rewrite(self):
        for name in self.CLEAN:
            with self.subTest(name):
                done = self.audited(dict(STATIC_PROGRAMS)[name])
                self.assertEqual(counter(done, "M1.rewrite.static"), 0)
                for site in self.STATIC_SITES:
                    self.assertEqual(counter(done, "M1.rewrite_site.static." + site), 0, site)

    def test_data_aggregate_and_volatile_statics_are_counted_apart(self):
        done = self.audited(STATIC_SIBLINGS)
        self.assertGreater(counter(done, "S2e7.id_decls_static"), 0)
        self.assertEqual(counter(done, "S2e7.id_decls_static_agg"), 0)
        self.assertEqual(counter(done, "S2e7.id_decls_static_vol"), 0)
        done = self.audited(STATIC_AGGREGATES)
        self.assertGreater(counter(done, "S2e7.id_decls_static_agg"), 0)
        done = self.audited(STATIC_QUALIFIED)
        self.assertGreater(counter(done, "S2e7.id_decls_static_vol"), 0)

    def test_function_pointer_statics_stay_on_m1(self):
        for flags in FLAGS:
            done = self.audited(STATIC_FUNCPTR, flags)
            self.assertGreater(counter(done, "M1.rewrite.static.funcptr"), 0, flags)
            self.assertEqual(counter(done, "S2e7.id_insns_static"), 0, flags)

    def test_a_name_whose_alias_would_be_truncated_is_not_stamped(self):
        # 63 bytes cap the alias `name#__sl<function>_<seq>`; it is never stamped when
        # the suffix could be cut, and a cut alias is not even recognised as a static.
        for name in ("name58", "name62"):
            with self.subTest(name):
                for flags in FLAGS:
                    done = self.audited(dict(STATIC_PROGRAMS)[name], flags)
                    self.assertEqual(counter(done, "S2e7.id_insns_static"), 0, flags)
                    self.assertEqual(counter(done, "S2e7.static_link_name_mismatch"), 0, flags)
                    self.assertEqual(counter(done, "S2e7.static_linked") + counter(done, "S2e7.static_unlinked"),
                                     counter(done, "S2e7.static_published"), flags)
        done = self.audited(dict(STATIC_PROGRAMS)["name58"])
        self.assertGreater(counter(done, "S2e7.static_name_long"), 0)

    def test_130_statics_in_one_block_resolve_each_to_its_own_object(self):
        for flags in FLAGS:
            done = self.audited(static_many(130), flags)
            self.assertEqual(counter(done, "S2e7.id_decls_static"), 130, flags)
            self.assertEqual(counter(done, "S2e7.static_linked"), 130, flags)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_output_matches_the_parent_compiler(self):
        for name, source in STATIC_PROGRAMS + STATIC_INVALID:
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    audited = compile_source(source, flags, audit=True)
                    self.assertNotIn("internal error", audited.stderr)
                    self.assertNotIn("bind audit", audited.stderr)
                    for got in (new, audited):
                        self.assertEqual(got.returncode, old.returncode, got.stderr)
                        self.assertEqual(got.mac, old.mac, flags)
                        self.assertEqual(self.diagnostics(got), self.diagnostics(old))
                        self.assertEqual(got.stdout, old.stdout)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_known_bug_fixtures_keep_the_parents_output(self):
        # BUG-194 (field name), BUG-195/206 (rejected valid statics) and BUG-205 (hiding for-init
        # pointer) fail or miscompile in the parent: the new compiler must not change one byte.
        for name in ("bug194", "bug195", "bug205", "bug206"):
            source = (ROOT / "tests" / "known-bugs" / (name + ".c")).read_text()
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags, audit=True)
                    self.assertEqual(new.returncode, old.returncode, new.stderr)
                    self.assertEqual(new.mac, old.mac, flags)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_reports_match_the_parent_and_carry_no_placeholder(self):
        env = {"DCC_MIR_REPORT": "1", "DCC_MIR_OBJECT_REPORT": "1", "DCC_MIR_SLOT_REPORT": "1",
               "DCC_MIR_MACHINE_REPORT": "1"}
        for name, source in STATIC_PROGRAMS:
            with self.subTest(name):
                for flags in ((), ("-g",), ("-fno-narrow",)):
                    old = compile_source(source, flags, compiler=PARENT, extra_env=env)
                    new = compile_source(source, flags, audit=True, extra_env=env)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))
                    self.assertEqual(new.mac, old.mac)
                    self.assertIsNone(re.search(r"#d\d", new.stderr + new.stdout + new.mac), flags)

    def test_output_is_independent_of_the_audit(self):
        helper = BindIdTests()
        for name, source in STATIC_PROGRAMS + STATIC_INVALID:
            with self.subTest(name):
                helper.identical(source)


BARRIER_STRUCT = """\
int sink;
static int f(int n)
{
    int r = 0;
    {
        struct S { int a; char b; } v, w[2], *p = &v;
        const struct C { int c; } k = { 3 };
        volatile struct V { int x; } vv;
        v.a = n; w[1].a = n + 1; p->b = 2; vv.x = k.c;
        r += v.a + w[1].a + p->b + vv.x;
    }
    {
        union U { int i; char c[2]; } u;
        struct S { long l; } v;
        u.i = n; v.l = u.c[0];
        r += (int)v.l;
    }
    return r;
}
int main(void) { return f(2); }
"""

BARRIER_ENUM = """\
static int f(int n)
{
    int r = 0;
    {
        enum { A = 1, B = A + 2, C = 2 } e = B, *pe = &e;
        enum E { X, Y = 5 } ex = Y, ey[2];
        ey[1] = X; r += e + *pe + ex + ey[1] + C;
    }
    for (enum { Q = 1, R } i = Q; i < R + n; i++) r += i;
    for (enum F { M = 3 } m = M; m < 5; m++) r += m;
    return r;
}
int main(void) { return f(2); }
"""

BARRIER_HIDES = """\
enum { E = 6, G = 7 };
int g;
static int f(int n)
{
    int r = 0;
    { enum { Q = 1 } E = Q; r += E + n; }
    { int B = 4; { enum { B = 2 } z = B; r += z + B; } r += B; }
    { enum { H = 5 } G = H, w = G; r += G + w; }
    r += E + G;
    return r;
}
int main(void) { return f(1) + g; }
"""

BARRIER_FOR_HIDES = """\
enum { B = 6 };
int g(int n)
{
    int r = 0;
    for (enum { Q = 1 } B = Q; B < n; ++B) r += B;
    return r;
}
int main(void) { return g(3); }
"""

BARRIER_FALLBACKS = """\
typedef int T;
static int f(int n)
{
    int r = 0;
    { struct Only { int a; }; struct Only o; o.a = n; r += o.a; }
    { enum { OnlyE = 3 }; r += OnlyE; }
    { typedef struct TS { int a; } TD; TD d; d.a = n; r += d.a; }
    { _Static_assert(sizeof(struct SA { int a; }) == 2, "x"); r += 1; }
    { struct { int a; } an; an.a = n; r += an.a; }
    { union { int i; char c; } au = { 1 }; r += au.i; }
    { struct Outer { struct Inner { int i; } in; int o; } ov; ov.in.i = n; ov.o = 1; r += ov.in.i + ov.o; }
    { struct Holder { enum { HK = 2 } k; } h; h.k = HK; r += h.k; }
    { char buf[sizeof(struct Dim { int a; int b; })]; r += sizeof(buf); }
    { enum { SZ = sizeof(int) } sz = SZ; r += sz; }
    return r;
}
int main(void) { return f(2); }
"""

BARRIER_REPLAYS = """\
#define DECL struct M { int a; int b; } mv;
#define DECLE enum { MQ = 4 } me = MQ;
static int inl(int a) { struct S { int x; } s; s.x = a; return s.x; }
static int f(int n)
{
    int r = 0;
    { DECL mv.a = n; r += mv.a; }
    { DECL mv.b = n; r += mv.b; }
    { DECLE r += me; }
    { DECLE r += me; }
    switch (n) { case 0: ; struct Sw { int a; } sw; sw.a = 1; r += sw.a; break; default: break; }
    return r + inl(1) + inl(n);
}
int main(void) { return f(2); }
"""

BARRIER_INVALID = (
    ("tag_clash", "int main(void) { struct S { int a; } v; struct S { int b; } w; return 0; }\n"),
    ("enum_clash", "int main(void) { enum { Q } v; enum { Q } w; return 0; }\n"),
    ("dup_enumerator", "int main(void) { enum { Q = 1, Q = 2 } v; return 0; }\n"),
    ("dup_field", "int main(void) { struct S { int a; int a; } v; return 0; }\n"),
    ("bad_value", "int main(int n) { enum { Q = n } v; return 0; }\n"),
    ("bad_declarator", "int main(void) { struct S { int a; } v, w[0]; return 0; }\n"),
    ("bad_init", "int main(void) { struct S { int a; } v = 1, w; return 0; }\n"),
    ("object_then_tag_var", "int main(void) { struct S { int a; } v; int v; return 0; }\n"),
    ("unknown_member", "int main(void) { struct S { int a; } v; return v.zz; }\n"),
    ("recursive", "int main(void) { struct S { struct S x; } v; return 0; }\n"),
)

BARRIER_PROGRAMS = (("struct", BARRIER_STRUCT), ("enum", BARRIER_ENUM), ("hides", BARRIER_HIDES),
                    ("for_hides", BARRIER_FOR_HIDES), ("fallbacks", BARRIER_FALLBACKS),
                    ("replays", BARRIER_REPLAYS))


class BarrierSpanIdentity(unittest.TestCase):
    def audited(self, source, flags=()):
        done = compile_source(source, flags, audit=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertNotIn("identity pass and M1", done.stderr)
        self.assertNotIn("bind audit", done.stderr)
        return done

    @staticmethod
    def diagnostics(done):
        return re.sub(r"\S*/t\.c", "t.c", "".join(
            line + "\n" for line in done.stderr.splitlines() if not line.startswith("; BIND-STATS")))

    def test_enum_and_named_tag_defining_spans_are_bound(self):
        for flags in FLAGS:
            done = self.audited(BARRIER_STRUCT, flags)
            self.assertGreaterEqual(counter(done, "S2e8.span_bound_struct"), 5, flags)
            self.assertEqual(counter(done, "M1.rewrite.struct.flag_unbound"), 0, flags)
            self.assertEqual(counter(done, "S2c2.id_m1_agree"), counter(done, "S2c2.id_insns"), flags)
            done = self.audited(BARRIER_ENUM, flags)
            self.assertGreaterEqual(counter(done, "S2e8.span_bound_enum"), 4, flags)
            self.assertEqual(counter(done, "S2c2.id_m1_agree"), counter(done, "S2c2.id_insns"), flags)
            self.assertEqual(counter(done, "S2c2.id_unpublished_live"), 0, flags)
            self.assertEqual(counter(done, "S2c2.double_publish"), 0, flags)

    def test_anonymous_nested_and_tag_only_spans_keep_the_barrier(self):
        done = self.audited(BARRIER_FALLBACKS)
        self.assertGreaterEqual(counter(done, "S2e8.span_fallback.anon"), 2)
        self.assertGreaterEqual(counter(done, "S2e8.span_fallback.tag_only"), 2)
        self.assertGreaterEqual(counter(done, "S2e8.span_fallback.skip_failed"), 3)
        self.assertGreaterEqual(counter(done, "S2e8.span_fallback.nested"), 1)
        self.assertEqual(counter(done, "S2e8.span_bound_struct") + counter(done, "S2e8.span_bound_enum"), 0)
        self.assertGreater(counter(done, "M1.rewrite.struct.flag_unbound"), 0)

    def test_objects_and_enumerators_hide_each_other_as_before(self):
        for flags in FLAGS:
            done = self.audited(BARRIER_HIDES, flags)
            self.assertGreater(counter(done, "S2e8.span_bound_enum"), 0, flags)
            done = self.audited(BARRIER_FOR_HIDES, flags)
            self.assertGreater(counter(done, "S2e8.enum_hidden_pin"), 0, flags)

    def test_replays_bind_each_replayed_span(self):
        for flags in FLAGS:
            done = self.audited(BARRIER_REPLAYS, flags)
            self.assertGreaterEqual(counter(done, "S2e8.span_bound_struct"), 3, flags)
            self.assertGreaterEqual(counter(done, "S2e8.span_bound_enum"), 2, flags)

    def test_no_placeholder_leaks_into_the_output(self):
        env = {"DCC_MIR_REPORT": "1", "DCC_MIR_OBJECT_REPORT": "1", "DCC_MIR_SLOT_REPORT": "1",
               "DCC_MIR_MACHINE_REPORT": "1"}
        for name, source in BARRIER_PROGRAMS:
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True, extra_env=env)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertIsNone(re.search(r"#d\d", done.stderr + done.stdout + done.mac), flags)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_output_and_diagnostics_match_the_parent_compiler(self):
        # BUG-208 (`for (enum { Q = 1 } B = Q; ...)` with a file-scope enumerator B) miscompiles in the
        # parent and is pinned: for_hides must still match it byte for byte.
        for name, source in BARRIER_PROGRAMS + BARRIER_INVALID:
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    new = compile_source(source, flags)
                    audited = compile_source(source, flags, audit=True)
                    self.assertNotIn("internal error", audited.stderr)
                    self.assertNotIn("bind audit", audited.stderr)
                    for got in (new, audited):
                        self.assertEqual(got.returncode, old.returncode, got.stderr)
                        self.assertEqual(got.mac, old.mac, flags)
                        self.assertEqual(self.diagnostics(got), self.diagnostics(old))
                        self.assertEqual(got.stdout, old.stdout)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_reports_match_the_parent_compiler(self):
        env = {"DCC_MIR_REPORT": "1", "DCC_MIR_OBJECT_REPORT": "1", "DCC_MIR_SLOT_REPORT": "1",
               "DCC_MIR_MACHINE_REPORT": "1"}
        for name, source in BARRIER_PROGRAMS:
            with self.subTest(name):
                for flags in ((), ("-g",), ("-fno-narrow",)):
                    old = compile_source(source, flags, compiler=PARENT, extra_env=env)
                    new = compile_source(source, flags, audit=True, extra_env=env)
                    self.assertEqual(self.diagnostics(new), self.diagnostics(old))
                    self.assertEqual(new.mac, old.mac)

    def test_output_is_independent_of_the_audit(self):
        helper = BindIdTests()
        for name, source in BARRIER_PROGRAMS + BARRIER_INVALID:
            with self.subTest(name):
                helper.identical(source)

OBJMERGE_SLICE = """\
#include <stdio.h>

int g[8];

int f1(int n)
{
    int x = 1, s = 0, i;
    int *p = g;
    for (i = 0; i < n; i++) s += x + *p;
    {
        int x = 5;
        int *p = g + 1;
        i = 0;
        while (i < n) { s += x + *p; x++; i++; }
        do { s += x; x--; } while (x > 3);
    }
    i = 0;
    while (i < n) { s += x; i++; }
    while (s > 100) { int x = 2; s -= x; }
    return s;
}

int f2(int n)
{
    int x = 1, s = 0, j;
    for (int x = 0; x < n; x++) {
        j = 0;
        while (j < n) { s += x + j; j++; }
        for (int j = 0; j < x; j++) s += j;
    }
    j = 0;
    while (j < n) { s += x; j++; }
    return s;
}

int f3(int n)
{
    int x = 1, s = 0, k = 0;
    {
        int x = 2;
        {
            int x = 3;
            while (k < n) {
                switch (k) {
                case 0: s += x; break;
                case 1: s += x * 2; goto next;
                default: s += 1;
                }
                s++;
            next:
                k++;
            }
        }
        k = 0;
        while (k < n) { s += x; k++; }
    }
    {
        int x = 9;
        k = 0;
        while (k < n) { s += x; k++; }
    }
    k = 0;
    while (k < n) { s += x; k++; }
    return s;
}

int main(void)
{
    g[0] = 1; g[1] = 2;
    printf("%d %d %d\\n", f1(4), f2(3), f3(3));
    return 0;
}
"""

OBJMERGE_FAMILIES = """\
#include <stdio.h>

struct S { int a; int b; };
int grow[2][3];

int f5(int n)
{
    int x = 1, y = 2, z = 3, w = 4, v = 5, q = 6, r = 7, s = 0, i;
    struct S st = { 1, 2 };
    volatile int vo = 1;
    float fl = 1.0f;
    int *pt = grow[0];
    int ar[3] = { 1, 2, 3 };
    {
        int x[3] = { 1, 2, 3 };
        int *y = grow[1];
        const int z = 9;
        volatile int w = 2;
        float v = 2.0f;
        struct S q = { 3, 4 };
        static int r = 5;
        int st = 7;
        float fl = 0;
        int vo = 8;
        i = 0;
        while (i < n) { s += x[0] + *y + z + w + (int)v + q.a + r + st + vo + (int)fl; i++; }
    }
    i = 0;
    while (i < n) { s += x + y + z + w + (int)v + q + r + pt[0] + ar[0] + st.a + vo + (int)fl; i++; }
    return s;
}

int fv(int n)
{
    int a = 1, s = 0, i = 0;
    {
        int a[n];
        a[0] = 2;
        while (i < n) { s += a[0]; i++; }
    }
    return s + a;
}

int main(void)
{
    grow[1][0] = 3;
    printf("%d %d\\n", f5(3), fv(4));
    return 0;
}
"""

OBJMERGE_NO_HIDER = """\
#include <stdio.h>

int f(int n)
{
    int x = 1, s = 0, i;
    {
        int x = 4;
        for (i = 0; i < 1; i++) s += x;
    }
    i = 0;
    {
        while (i < n) { s += x; i++; }
        int x = 2;
        s += x;
    }
    while (s > 100) { int x = 2; s -= x; }
    return s;
}

int main(void)
{
    printf("%d\\n", f(5));
    return 0;
}
"""

OBJMERGE_ROW_FUNCTION_POINTER = """\
#include <stdio.h>

int garr[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
int fnh(int v) { return v + 1; }

int f(int n)
{
    int d = 1, a = 2, s = 0, i = 0;
    {
        int (*d)[4] = &garr[1];
        int (*a)(int) = fnh;
        while (i < n) { s += (*d)[1] + a(i); i++; }
    }
    return s + d + a;
}

int main(void)
{
    printf("%d\\n", f(3));
    return 0;
}
"""

OBJMERGE_ANONYMOUS_STRUCT = """\
#include <stdio.h>

int g(int n)
{
    int b = 1, s = 0, i = 0;
    {
        struct { int q; } b = { 3 };
        while (i < n) { s += b.q; i++; }
    }
    return s + b;
}

int main(void)
{
    printf("%d\\n", g(3));
    return 0;
}
"""

OBJMERGE_ELIGIBLE = (("slice", OBJMERGE_SLICE), ("families", OBJMERGE_FAMILIES))
OBJMERGE_RESIDUE = (("row_function_pointer", OBJMERGE_ROW_FUNCTION_POINTER),
                    ("anonymous_struct", OBJMERGE_ANONYMOUS_STRUCT))

# A block alias `name#b<id>#<n>` is cut to 63 characters, so a name of 62 or
# more loses `#b` and M1 cuts its range at the first forward branch.
OBJMERGE_LONG_NAME = """\
int g(int n)
{
    int %(N)s = 1, s = 0, i = 0;
    {
        int %(N)s = 5;
        if (n > 2) s++; else s--;
        while (i < n) { s += i; i++; }
    }
    return s + %(N)s;
}

int main(void) { return g(3); }
"""

# An eligible outer hider and a same-named inner hider whose span the bind gave
# up on; the scanner clips the span's declared names to 31 characters.
OBJMERGE_NESTED_BARRIER = """\
int g(int n)
{
    int %(N)s = 1, s = 0, i = 0;
    {
        int *%(N)s = &s;
        {
            %(INNER)s
            while (i < n) { s += i; i++; }
        }
        while (i < n + 2) { s += 2; i++; }
    }
    return s + %(N)s;
}

int main(void) { return g(3); }
"""
OBJMERGE_BARRIER_INNER = (("anonymous_struct", "struct { int q; } %(N)s = { 3 };"),
                          ("anonymous_union", "union { int q; char c; } %(N)s = { 3 };"))
OM_NAME_LENGTHS = (30, 31, 32, 40, 61, 62)

# An older eligible block hider, then a newer open declaration of the same
# spelling that has no slot (pruned) or no identity; M1 still aliases it.
OBJMERGE_PRUNED_HIDER = """\
struct S { int x; };
int g[8];
int acc;

int f(int n, char d)
{
    int i;
    {
        struct S d = { 8 };
        {
            %(DECL)s
            i = 0;
            while (i < n) {
                i++;
                acc += g[i & 3];
            }
        }
        acc += d.x;
    }
    return acc + i;
}

int main(void) { return f(3, 1); }
"""
OBJMERGE_PRUNED_DECLS = (("unused_int", "int d;"), ("extern", "extern int d;"),
                         ("register", "register int d;"), ("two_declarators", "int d, e;"),
                         ("twice", "int d; int d;"))


def objmerge_name(length):
    return "n" * (length - 2) + "_x"


OBJMERGE_RESIDUE += (
    ("long_name_62", OBJMERGE_LONG_NAME % {"N": objmerge_name(62)}),
    ("nested_barrier_40", OBJMERGE_NESTED_BARRIER % {
        "N": objmerge_name(40), "INNER": OBJMERGE_BARRIER_INNER[0][1] % {"N": objmerge_name(40)}}),
) + tuple(("pruned_" + label, OBJMERGE_PRUNED_HIDER % {"DECL": decl})
          for label, decl in OBJMERGE_PRUNED_DECLS)

def objmerge_m1_sites(done):
    return sum(int(v) for v in re.findall(
        r"\bM1\.rewrite_site\.[a-z_.]*objmerge[a-z_.]*=(\d+)", done.stderr))


def objmerge_ineligible(done):
    return sum(int(v) for v in re.findall(r"\bOM\.hider_ineligible\.[a-z_]+=(\d+)", done.stderr))


# -g lowers no MIR, so there is no merge to stamp.
OM_FLAGS = ((), ("-gline",), ("-fno-narrow",))


class ObjectMergeIdentity(unittest.TestCase):
    def audited(self, source, flags=()):
        done = compile_source(source, flags, audit=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertNotIn("internal error", done.stderr)
        self.assertNotIn("identity pass and M1", done.stderr)
        self.assertNotIn("bind audit", done.stderr)
        return done

    def test_eligible_hiders_are_retargeted_by_declaration_id(self):
        for name, source in OBJMERGE_ELIGIBLE:
            with self.subTest(name):
                for flags in OM_FLAGS:
                    done = self.audited(source, flags)
                    self.assertGreater(counter(done, "OM.id_rewrite"), 0, flags)
                    self.assertEqual(objmerge_m1_sites(done), 0, flags)
                    self.assertEqual(counter(done, "OM.id_unbound"), 0, flags)
                    self.assertEqual(objmerge_ineligible(done), 0, flags)
                    self.assertEqual(counter(done, "OM.range_cut"), 0, flags)
                    self.assertEqual(counter(done, "S2c2.id_m1_agree"), counter(done, "S2c2.id_insns"), flags)

    def test_every_hider_kind_and_class_is_stamped(self):
        slice_done = self.audited(OBJMERGE_SLICE)
        self.assertGreater(counter(slice_done, "OM.id_stamped.slice.A"), 0)
        self.assertGreater(counter(slice_done, "OM.id_stamped.for_init.A"), 0)
        done = self.audited(OBJMERGE_FAMILIES)
        for key in ("float.A", "pointer.B", "array.B", "volatile.B", "const.B", "struct.B",
                    "static.B", "vla.B"):
            self.assertGreater(counter(done, "OM.id_stamped." + key), 0, key)

    def test_a_hider_declared_after_the_loop_or_an_unrolled_for_stamps_nothing(self):
        for flags in OM_FLAGS:
            done = self.audited(OBJMERGE_NO_HIDER, flags)
            self.assertEqual(counter(done, "OM.id_stamped"), 0, flags)
            self.assertEqual(objmerge_m1_sites(done), 0, flags)

    def test_row_pointer_function_pointer_and_anonymous_struct_hiders_stay_on_m1(self):
        done = self.audited(OBJMERGE_ROW_FUNCTION_POINTER)
        self.assertGreater(objmerge_ineligible(done), 0)
        self.assertGreater(objmerge_m1_sites(done), 0)
        self.assertEqual(counter(done, "OM.id_stamped"), 0)
        done = self.audited(OBJMERGE_ANONYMOUS_STRUCT)
        self.assertGreater(counter(done, "OM.id_unbound"), 0)
        self.assertGreater(objmerge_m1_sites(done), 0)
        self.assertEqual(counter(done, "OM.id_stamped"), 0)

    def test_a_hider_whose_block_alias_loses_its_marker_stays_on_m1(self):
        for length, stamped in ((61, True), (62, False)):
            with self.subTest(length):
                source = OBJMERGE_LONG_NAME % {"N": objmerge_name(length)}
                for flags in OM_FLAGS:
                    done = self.audited(source, flags)
                    self.assertEqual(counter(done, "OM.long_name_skipped") == 0, stamped, flags)
                    self.assertEqual(counter(done, "OM.id_stamped") > 0, stamped, flags)

    def test_a_nested_hider_the_scanner_clips_is_never_passed_over(self):
        for length in OM_NAME_LENGTHS:
            for label, inner in OBJMERGE_BARRIER_INNER:
                with self.subTest(length=length, inner=label):
                    names = {"N": objmerge_name(length)}
                    source = OBJMERGE_NESTED_BARRIER % dict(names, INNER=inner % names)
                    done = self.audited(source)
                    self.assertGreater(counter(done, "OM.id_unbound"), 0)

    def test_a_newer_pruned_or_invisible_declaration_is_the_hider_without_identity(self):
        for label, decl in OBJMERGE_PRUNED_DECLS:
            with self.subTest(label):
                source = OBJMERGE_PRUNED_HIDER % {"DECL": decl}
                for flags in OM_FLAGS:
                    done = self.audited(source, flags)
                    self.assertGreater(objmerge_ineligible(done), 0, flags)
                    self.assertGreater(objmerge_m1_sites(done), 0, flags)
                    self.assertEqual(counter(done, "OM.id_stamped"), 0, flags)

    def test_no_placeholder_leaks_into_the_output(self):
        env = {"DCC_MIR_REPORT": "1", "DCC_MIR_OBJECT_REPORT": "1", "DCC_MIR_SLOT_REPORT": "1",
               "DCC_MIR_MACHINE_REPORT": "1"}
        for name, source in OBJMERGE_ELIGIBLE + OBJMERGE_RESIDUE:
            with self.subTest(name):
                for flags in FLAGS:
                    done = compile_source(source, flags, audit=True, extra_env=env)
                    self.assertEqual(done.returncode, 0, done.stderr)
                    self.assertIsNone(re.search(r"#d\d", done.stderr + done.stdout + done.mac), flags)

    @unittest.skipUnless(PARENT.exists(), "build/dcc-parent not present")
    def test_output_matches_the_parent_compiler(self):
        for name, source in OBJMERGE_ELIGIBLE + OBJMERGE_RESIDUE + (("no_hider", OBJMERGE_NO_HIDER),):
            with self.subTest(name):
                for flags in FLAGS:
                    old = compile_source(source, flags, compiler=PARENT)
                    for audit in (False, True):
                        new = compile_source(source, flags, audit=audit)
                        self.assertEqual(new.returncode, old.returncode, new.stderr)
                        self.assertEqual(new.mac, old.mac, flags)
                        self.assertEqual(new.stdout, old.stdout)


if __name__ == "__main__":
    unittest.main()
