/* K&R calls, pointer assignments and struct assignments through block locals:
 * the arguments keep their promoted width, a pointer stored through a block
 * pointer advances by the element size, and a struct assigned from a call
 * lands in the block local's own slot. Each shape also runs with the locals at
 * function scope, which must print the same hash. */
#include <stdint.h>
#include <stdio.h>

struct S2 {
    int16_t m0;
    uint8_t m1;
    uint32_t m2[2];
    uint8_t m3;
};

struct Rec {
    int16_t a;
    uint8_t b;
    int32_t c;
};

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

static uint32_t by_value_arg(x0, x1, x3)
    int32_t x0;
    struct S2 x1;
    unsigned short x3;
{
    return (uint32_t)(x3 | 1) + x1.m1 + (uint32_t)x0;
}

static int32_t mixed_arg(a, b, c)
    uint8_t a;
    int16_t b;
    int32_t c;
{
    return a * 1000L + b + c;
}

static struct Rec mk(int16_t a, uint8_t b, int32_t c)
{
    struct Rec r;

    r.a = a;
    r.b = b;
    r.c = c;
    return r;
}

static uint32_t blk_knr(void)
{
    uint32_t h = 0;
    {
        struct S2 *p = &(struct S2){ 7305, 3, { 1, 2 }, 9 };
        uint8_t k = 250;
        int8_t s = -7;
        int16_t w = -300;

        h = step(h, by_value_arg((int32_t)1, (*p), 4));
        h = step(h, by_value_arg((int32_t)70000L, *p, k));
        h = step(h, mixed_arg(k, w, (int32_t)100000L));
        h = step(h, mixed_arg(s, s, (int32_t)s));
    }
    return h;
}

static uint32_t fn_knr(void)
{
    uint32_t h = 0;
    struct S2 *p = &(struct S2){ 7305, 3, { 1, 2 }, 9 };
    uint8_t k = 250;
    int8_t s = -7;
    int16_t w = -300;

    h = step(h, by_value_arg((int32_t)1, (*p), 4));
    h = step(h, by_value_arg((int32_t)70000L, *p, k));
    h = step(h, mixed_arg(k, w, (int32_t)100000L));
    h = step(h, mixed_arg(s, s, (int32_t)s));
    return h;
}

static uint32_t blk_pp(void)
{
    uint32_t h = 0;
    uint16_t a[6] = { 10, 20, 30, 40, 50, 60 };
    uint16_t *tab[3];
    int i;

    for (i = 0; i < 3; i++)
        tab[i] = &a[i * 2];
    for (i = 0; i < 3; i++) {
        uint16_t *p = tab[i];
        uint16_t **pp = &tab[i];

        if (p)
            *pp = p + 1;
        h = step(h, **pp);
    }
    {
        uint16_t **pp = tab;
        uint16_t *q = a;

        pp[2] = q + 5;
        *pp = &q[3];
        h = step(h, *tab[2] + *tab[0]);
        h = step(h, (int32_t)(tab[2] - tab[0]));
    }
    return h;
}

static uint32_t fn_pp(void)
{
    uint32_t h = 0;
    uint16_t a[6] = { 10, 20, 30, 40, 50, 60 };
    uint16_t *tab[3];
    uint16_t *p;
    uint16_t **pp;
    uint16_t *q;
    int i;

    for (i = 0; i < 3; i++)
        tab[i] = &a[i * 2];
    for (i = 0; i < 3; i++) {
        p = tab[i];
        pp = &tab[i];

        if (p)
            *pp = p + 1;
        h = step(h, **pp);
    }
    pp = tab;
    q = a;
    pp[2] = q + 5;
    *pp = &q[3];
    h = step(h, *tab[2] + *tab[0]);
    h = step(h, (int32_t)(tab[2] - tab[0]));
    return h;
}

static uint32_t blk_struct(void)
{
    uint32_t h = 0;
    {
        struct Rec r;
        struct Rec s;
        struct Rec *p = &s;

        r = mk(-3, 200, 70000L);
        h = step(h, r.a);
        h = step(h, r.b);
        h = step(h, r.c);
        *p = mk(5, 6, 7);
        h = step(h, s.a + s.b + s.c);
        r = *p;
        p = &r;
        h = step(h, p->a * 100L + p->b);
        p->c = mk(1, 2, -9).c;
        h = step(h, r.c);
        s = r;
        h = step(h, s.c * 3L);
    }
    return h;
}

static uint32_t fn_struct(void)
{
    uint32_t h = 0;
    struct Rec r;
    struct Rec s;
    struct Rec *p = &s;

    r = mk(-3, 200, 70000L);
    h = step(h, r.a);
    h = step(h, r.b);
    h = step(h, r.c);
    *p = mk(5, 6, 7);
    h = step(h, s.a + s.b + s.c);
    r = *p;
    p = &r;
    h = step(h, p->a * 100L + p->b);
    p->c = mk(1, 2, -9).c;
    h = step(h, r.c);
    s = r;
    h = step(h, s.c * 3L);
    return h;
}

int main(void)
{
    uint32_t x;
    uint32_t y;

    x = blk_knr();
    y = fn_knr();
    printf("knr %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_pp();
    y = fn_pp();
    printf("pp %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_struct();
    y = fn_struct();
    printf("struct %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    return 0;
}
