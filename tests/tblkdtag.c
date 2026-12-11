/* Check sizeof, offsetof, casts, array dimensions and member typing for
 * struct, union and enum tags and enumerators that a nested block defines or
 * shadows; the block is not replayed when the AST is built. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct a { int16_t m; int16_t n; };
union u { int16_t s; };
enum { K = 3 };

static int32_t block_only_tag(void)
{
    int32_t r = 0;
    {
        struct b { int32_t m; int32_t n; } v = { 70000L, 2 };
        r += (int)sizeof(struct b);
        r += (int)sizeof(struct b[3]);
        r += (int)(sizeof(v) - sizeof(struct b));
    }
    return r;
}

static int32_t shadowed_tags(void)
{
    int32_t r = 0;
    {
        struct a { int32_t m; int32_t n; } v = { 70000L, 2 };
        union u { int32_t s; int16_t b[4]; } w;
        w.b[0] = 5;
        r += (int)sizeof(struct a);
        r += (int)sizeof(union u);
        r += (int)(&v.n - &v.m);
        r += v.n + w.b[0];
    }
    r += (int)sizeof(struct a);
    r += (int)sizeof(union u);
    return r;
}

static int32_t loops_and_enums(void)
{
    int32_t r = 0;
    int i;

    for (i = 0; i < 3; ++i) {
        struct c { int32_t x; int32_t y; } k = { 1L, 2 };
        enum e { E0, E1, E2 };
        r += (int)sizeof(struct c) * (i + 1);
        r += E2;
        r += k.y;
    }
    return r;
}

static int32_t nested_depth(void)
{
    int32_t r = 0;
    {
        struct a { int32_t m; int32_t n; int32_t p; } outer = { 1L, 2L, 3L };
        {
            struct a { int16_t m; } inner = { 4 };
            r += (int)sizeof(struct a);
            r += inner.m;
        }
        r += (int)sizeof(struct a);
        r += (int)(&outer.p - &outer.m);
    }
    return r;
}

static int32_t array_dimension(void)
{
    int32_t r = 0;
    {
        struct d { int32_t m; int32_t n; };
        char buf[sizeof(struct d)];
        r += (int)sizeof(buf);
        switch (sizeof(struct d)) {
        case 8: r += 100; break;
        default: r += 1; break;
        }
    }
    return r;
}

static int32_t shadowed_enum(void)
{
    int32_t r = 0;
    {
        enum { K = 9 };
        r += K;
        r += (int)sizeof(char[K]);
        r += (int)sizeof(int32_t[K]);
    }
    return r + K;
}

static int32_t tag_casts(int32_t x)
{
    int32_t r = 0;
    {
        struct a { int32_t p; int32_t q; int32_t z; };
        struct a arr[3];
        struct a *pp;
        int i;

        for (i = 0; i < 3; ++i) {
            arr[i].p = i + x;
            arr[i].q = i * 2;
            arr[i].z = 7;
        }
        pp = arr;
        r += ((struct a *)arr)->p + ((struct a *)arr)[1].q;
        r += ((struct a *)pp + 1)->z;
        r += (int32_t)sizeof(*(struct a *)arr);
        r += (int32_t)((char *)((struct a *)arr + 2) - (char *)arr);
        r += (int32_t)((struct a *)((char *)arr + 24) - (struct a *)arr);
        r += *(int32_t *)&((struct a *)arr)[1].q;
        r += (int32_t)offsetof(struct a, z);
        {
            struct a *q = &(struct a){ 4, 5, 6 };

            r += q->z + (int32_t)sizeof(*q);
        }
    }
    {
        union u { int32_t l; int16_t h[2]; } w;

        w.l = x * 70000L;
        r += ((union u *)&w)->h[1] + (int32_t)sizeof(*(union u *)&w);
    }
    return r + (int32_t)offsetof(struct a, n) + (int32_t)sizeof(*(struct a *)0);
}

static int32_t block_only_cast(int32_t x)
{
    int32_t r = 0;
    {
        struct b { int32_t m; int32_t n; } v = { x, 3 };

        r += ((struct b *)&v)->n + (int32_t)offsetof(struct b, n);
        r += (int32_t)sizeof(*(struct b *)&v);
    }
    return r;
}

struct fi { int16_t a; };
static int32_t fi_buf[64];

/* A tag defined in a for-init belongs to the statement: the body sees it,
 * nested blocks and loops may shadow it, and it is gone after the loop. */
static int32_t for_init_tags(int32_t x)
{
    int32_t r = 0;
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    {
        struct fi { int32_t a, b, c; } t = { x, 2, 3 };
        for (; t.a < x + 2; t.a++) {
#else
    for (struct fi { int32_t a, b, c; } t = { x, 2, 3 }; t.a < x + 2; t.a++) {
#endif
        struct fi u = t;

        r += u.a + (int32_t)sizeof(struct fi);
        r += (int32_t)((struct fi *)fi_buf + 2 - (struct fi *)fi_buf);
        {
            r += (int32_t)offsetof(struct fi, c);
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
            {
                struct fi { int8_t q; } z = { 1 };
                for (; z.q < 3; z.q++)
#else
            for (struct fi { int8_t q; } z = { 1 }; z.q < 3; z.q++)
#endif
                r += z.q + (int32_t)sizeof(struct fi);
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
            }
#endif
            r += (int32_t)sizeof(struct fi);
        }
    }
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    }
#endif
    r += (int32_t)sizeof(struct fi);
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    {
        union fu { int32_t i; int8_t c[4]; } v = { x };
        for (; v.i < x + 3; v.i++) {
#else
    for (union fu { int32_t i; int8_t c[4]; } v = { x }; v.i < x + 3; v.i++) {
#endif
        union fu { int8_t c[8]; } *p = 0;

        r += (int32_t)sizeof(union fu) + (int32_t)sizeof v;
        (void)p;
    }
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    }
#endif
    return r;
}

int main(void)
{
    printf("%ld\n", (long)block_only_tag());
    printf("%ld\n", (long)shadowed_tags());
    printf("%ld\n", (long)loops_and_enums());
    printf("%ld\n", (long)nested_depth());
    printf("%ld\n", (long)array_dimension());
    printf("%ld\n", (long)shadowed_enum());
    printf("%ld\n", (long)tag_casts(3));
    printf("%ld\n", (long)block_only_cast(5));
    printf("%ld\n", (long)for_init_tags(4));
    return 0;
}
