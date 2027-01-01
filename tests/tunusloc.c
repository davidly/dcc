/* Unused locals and dccpeep's dead stores (BUG-396). An unused local gives
 * its frame bytes to the next one, and a parameter that no pointer is kept to
 * lies before one that a pointer reads: every store to the live object has to
 * stay. fill() dirties the stack, so that a missing store shows. */
#include <stdio.h>
#include <stdint.h>

struct R { char c[20]; };
struct P { int16_t x, y; };
struct T { int16_t a, b, c; };
union U { int32_t l; char c[16]; };
struct H { char lo, hi; };
union V { int16_t i; struct H h; };
struct B { char pad[117]; union V u; };

int fails;

int five(void) { return 5; }

int fill(void)
{
    char used[200];
    int i;

    for (i = 0; i < 200; i++)
        used[i] = 9;
    return used[five()];
}

void check(const char *name, int got, int want)
{
    if (got != want) {
        printf("FAIL %s %d want %d\n", name, got, want);
        fails++;
    }
}

int sum(const int *p, int n)
{
    int s = 0;

    while (n-- > 0)
        s += *p++;
    return s;
}

int after_struct(void)
{
    struct R unused;
    int a[14] = { 1, 2, 3, 4 }, *p = a;

    return p[0] + p[9] * 10 + p[13] * 100;
}

int after_array(void)
{
    char unused[24];
    int a[14] = { 1, 2, 3, 4 }, *p = a;

    return p[3] + p[12] * 10 + p[13] * 100;
}

int after_union(void)
{
    union U unused;
    int a[14] = { 5 };

    return sum(a, 14);
}

int in_block(int n)
{
    int r = n;

    if (n) {
        struct R unused;
        int a[14] = { 1, 2, 3, 4 }, *p = a;

        r += p[13] + p[10];
    }
    return r;
}

int after_several(void)
{
    struct P one;
    int two[3];
    union U three;
    char a[30] = "abc", *p = a;

    return p[2] + p[29] + p[20] + p[10];
}

int stored(int n)
{
    struct R unused;
    int a[4], *p = a + 3;

    a[0] = n;
    a[1] = n + 1;
    a[2] = n + 2;
    a[3] = n + 3;
    return p[0] + p[-1] * 2 + p[-2] * 3 + p[-3] * 4;
}

/* A name declared twice, unused once. */
int unused_then_live(int n)
{
    int r = 0;

    if (n) {
        int a[10];
        int b[12] = { 1 }, *p = b;

        r += p[0] + p[11];
    }
    {
        int a[12] = { 2, 3 }, *p = a;

        r += p[1] + p[11];
    }
    return r;
}

int live_then_unused(int n)
{
    int r = 0;

    {
        int a[12] = { 2, 3 }, *p = a;

        r += p[1] + p[11];
    }
    if (n) {
        int a[10];
        int b[12] = { 1 }, *p = b;

        r += p[0] + p[11];
    }
    return r;
}

int inner_unused(int n)
{
    int a[12] = { 4 }, *p = a;

    if (n) {
        struct R a;
        int b[12] = { 1 }, *q = b;

        n = q[0] + q[11];
    }
    return n + p[0] + p[11];
}

int outer_unused(int n)
{
    struct R a;

    if (n) {
        int a[12] = { 1, 7 }, *q = a;

        n = q[1] + q[11];
    }
    return n;
}

int with_volatile(int n)
{
    volatile int unused[6];
    struct R also;
    volatile int v[3];
    int a[12] = { 1 }, *p = a;

    v[0] = n;
    v[0] = n + 1;
    return v[0] + p[11] + p[6];
}

static int small(int n)
{
    struct R unused;
    int a[14] = { 1, 2 }, *p = a;

    return p[n];
}

int inlined(int n) { return small(n) + small(n - 12); }

/* The live array crosses, or lies below, the reach of (ix-128). */
int deep(void)
{
    char pad[100];
    struct R unused;
    int a[24] = { 1, 2 }, *p = a;

    pad[five()] = 3;
    return p[1] + p[8] + p[15] + p[23] + pad[five()];
}

int below(void)
{
    char pad[130];
    struct R unused;
    int a[14] = { 6 }, *p = a;

    pad[five()] = 3;
    return p[0] + p[6] + p[13] + pad[five()];
}

/* The first parameter has no pointer to it, the second one has. */
int second_parameter(struct P p, struct T t)
{
    char *q = (char *)&t + 4;

    t.a = 7;
    t.b = 8;
    p.x = 3;
    return q[-4] * 10 + q[-2] + p.x;
}

int second_word(struct P p, struct T t)
{
    int16_t *q = &t.c;

    t.a = (int16_t)(p.y + 1);
    return q[-2] + q[0];
}

/* The second parameter has no pointer to it and ends beyond the slots that
 * IX reaches, so its last word is read through an address. */
int private_last_word(struct T t, struct B b)
{
    int16_t *q = &t.c;

    t.a = 7;
    b.u.h.lo = 5;
    b.u.h.hi = 1;
    return b.u.i + q[-2];
}

int main(void)
{
    struct P p = { 1, 2 };
    struct T t = { 11, 12, 13 };
    struct B b = { { 0 } };

    fill(); check("after_struct", after_struct(), 1);
    fill(); check("after_array", after_array(), 4);
    fill(); check("after_union", after_union(), 5);
    fill(); check("in_block", in_block(3), 3);
    fill(); check("after_several", after_several(), 'c');
    fill(); check("stored", stored(2), 30);
    fill(); check("unused_then_live", unused_then_live(1), 4);
    fill(); check("live_then_unused", live_then_unused(1), 4);
    fill(); check("inner_unused", inner_unused(1), 5);
    fill(); check("outer_unused", outer_unused(1), 7);
    fill(); check("with_volatile", with_volatile(4), 5);
    fill(); check("inlined", inlined(13), 2);
    fill(); check("deep", deep(), 5);
    fill(); check("below", below(), 9);
    check("second_parameter", second_parameter(p, t), 81);
    check("second_word", second_word(p, t), 16);
    check("private_last_word", private_last_word(t, b), 268);
    if (fails)
        return 1;
    printf("tunusloc completed with great success\n");
    return 0;
}
