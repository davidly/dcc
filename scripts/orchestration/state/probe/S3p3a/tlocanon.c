/* Function-local anonymous struct and union definitions are parsed several
 * times per function; each definition must stay one type whichever shape it
 * appears in: macro-expanded twice, nested, with anonymous members, in a
 * for-init, in loop bodies, in an inline callee and K&R function, with member
 * names unique, shared with a named struct and shared with a file-scope
 * anonymous struct. */
#include <stdint.h>
#include <stdio.h>

#define DECL(n) struct { int a; char b; } n

struct Named { int zq1; long zq2; };

static struct { int zq1; int zq2; } fileanon = { 7, 8 };

static int macro_twice(int k)
{
    DECL(x);
    DECL(y);
    x.a = k;
    x.b = 1;
    y.a = k + 1;
    y.b = 2;
    return x.a + y.a + x.b + y.b;
}

static int nested(int k)
{
    struct {
        struct { int a; int b; } in;
        union { int i; char c[2]; } un;
        int z;
    } o;
    o.in.a = k;
    o.in.b = 2;
    o.un.i = 300;
    o.z = 4;
    return o.in.a + o.in.b + o.un.c[0] + o.z;
}

static int members(int k)
{
    struct {
        int kind;
        union { int i; char c[2]; };
        struct { int p; int q; };
    } s;
    s.kind = k;
    s.i = 258;
    s.p = 3;
    s.q = 4;
    return s.kind + s.c[0] + s.c[1] + s.p + s.q;
}

static int for_init(int k)
{
    int t = 0;
    for (struct { int i; int lim; } c = { 0, 3 }; c.i < c.lim; c.i++)
        t += c.i + k;
    for (struct { int j; } d = { 1 }; d.j < 4; d.j++)
        t += d.j;
    return t;
}

static int loops(int k)
{
    int t = 0;
    int i;
    for (i = 0; i < 3; i++) {
        struct { int a; int b; } s = { 1, 2 };
        s.a += i + k;
        t += s.a + s.b;
    }
    while (t < 100) {
        union { int i; char c; } u;
        u.i = t;
        t += u.c + 20;
    }
    return t;
}

static inline int addp(int x)
{
    struct { int lo; int hi; } t;
    t.lo = x;
    t.hi = x + 1;
    return t.lo + t.hi;
}

static int inline_callee(int k)
{
    struct { int u; } own;
    own.u = addp(k) + addp(k + 2);
    return own.u + addp(3);
}

static int unique_names(int k)
{
    int t = 0;
    {
        struct { int uq1; int uq2; } s;
        s.uq1 = k;
        s.uq2 = 2;
        t += s.uq1 + s.uq2;
    }
    return t;
}

static int shared_named(int k)
{
    struct Named n;
    int t = 0;
    n.zq1 = k;
    n.zq2 = 3L;
    {
        struct { int zq1; int zq2; } s;
        s.zq1 = k + 1;
        s.zq2 = 2;
        t += s.zq1 + s.zq2 + n.zq1 + (int)n.zq2;
    }
    return t;
}

static int shared_file_anon(int k)
{
    int t = fileanon.zq1 + fileanon.zq2;
    for (struct { int zq1; int lim; } c = { 0, 3 }; c.zq1 < c.lim; c.zq1++)
        t += c.zq1 + k;
    return t;
}

static float float_pun(float f)
{
    union { float f; uint32_t u; } v;
    v.f = f;
    v.u += 0x00800000UL;
    return v.f;
}

static int kr(k)
int k;
{
    int t = 0;
    {
        struct { struct { int q1; int q2; } in; int q3; } o;
        o.in.q1 = k;
        o.in.q2 = 2;
        o.q3 = 3;
        t += o.in.q1 + o.in.q2 + o.q3;
    }
    {
        union { int q4; char q5; } u;
        u.q4 = k;
        t += u.q4 + u.q5;
    }
    return t;
}

int main(void)
{
    printf("macro %d\n", macro_twice(5));
    printf("nested %d\n", nested(5));
    printf("members %d\n", members(5));
    printf("for %d\n", for_init(5));
    printf("loops %d\n", loops(5));
    printf("inline %d\n", inline_callee(5));
    printf("unique %d\n", unique_names(5));
    printf("named %d\n", shared_named(5));
    printf("file %d\n", shared_file_anon(5));
    printf("float %d\n", (int)float_pun(1.0f));
    printf("kr %d\n", kr(6));
    return 0;
}
