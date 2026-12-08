/* Compound literals: omitted array extents taken from the initializer, sizeof
 * of a literal (never evaluated), a literal nested in another literal's call
 * argument inside blocks and loops, and the address of a pointer literal. */
#include <stdio.h>
#include <stdint.h>

struct S { int32_t a, b; };
struct A { int8_t m1; int8_t pad; int16_t m2; };

static int calls;

static int32_t sum(struct S s) { return s.a + s.b; }
static int32_t first(const int32_t *p) { return p[0] + p[1]; }
static int16_t bump(void) { ++calls; return 5; }

static int16_t *g_unsized = (int16_t[]){ 7, 8, 9, 10 };
static int16_t (*g_rows)[2] = (int16_t[][2]){ { 1, 2 }, { 3, 4 }, { 5, 6 } };

static void unsized(void)
{
    int16_t *a = (int16_t[]){ 1, 2, 3 };
    int32_t *b = (int32_t[]){ [2] = 5, 6 };
    int16_t (*c)[2] = (int16_t[][2]){ 1, 2, 3 };
    char *s = (char[]){ 'a', 'b', 'c', 'd', 0 };
    struct S *t = (struct S[]){ { 1, 2 }, { 3, 4 } };

    printf("%d %d %d\n", a[0], a[1], a[2]);
    printf("%ld %ld %ld %ld\n", (long)b[0], (long)b[2], (long)b[3],
           (long)sizeof((int32_t[]){ [2] = 5, 6 }));
    printf("%d %d %d %d\n", c[0][1], c[1][0], c[1][1], (int)sizeof((int16_t[][2]){ 1, 2, 3 }));
    printf("%s %d\n", s, (int)sizeof((char[]){ 'a', 'b', 'c', 0 }));
    printf("%ld %ld %d\n", (long)t[1].a, (long)t[1].b, (int)sizeof((struct S[]){ { 1, 2 }, { 3, 4 } }));
    printf("%d %d %d %d\n", g_unsized[0], g_unsized[3], g_rows[2][1], g_rows[1][0]);
}

static void sizes(void)
{
    int16_t i = 2;

    printf("%ld %ld\n", (long)sizeof((int16_t[3]){ 1, 2, 3 }), (long)sizeof((int32_t){ 1 }));
    printf("%d %d\n", (int)sizeof((struct S){ 1, 2 }), (int)sizeof((int16_t[3]){ 1, 2, 3 }[1]));
    printf("%d %d\n", (int)sizeof (int16_t[4]){ 0 }, (int)sizeof((int8_t[2][3]){ { 1 } }[0]));
    /* The operand of sizeof is not evaluated. */
    printf("%d %d %d\n", (int)sizeof((int16_t[2]){ bump(), i }), calls, i);
    for (i = 0; i < 2; ++i) {
        int16_t m = (int16_t)sizeof((struct S[]){ { bump(), 2 }, { 3, bump() } });
        printf("%d %d\n", m, calls);
    }
}

static void nested(void)
{
    int16_t k;

    { printf("%ld\n", (long)sum((struct S){ first((int32_t[2]){ 1, 2 }), 4 })); }
    for (k = 0; k < 2; ++k) {
        printf("%ld\n", (long)sum((struct S){ first((int32_t[2]){ k, 2 }), 4 + k }));
    }
    if (k == 2) {
        printf("%ld\n", (long)sum((struct S){ first((int32_t[]){ 3, 4, 5 }),
                                              first((int32_t[2]){ 6, 7 }) }));
    }
    printf("%ld\n", (long)sum((struct S){ first((int32_t[2]){ 1, 2 }), 4 }));
}

static void pointer_literals(void)
{
    struct A a = { 11, 0, 22 };
    struct A b = { 5, 0, 33 };
    struct A **p = &(struct A *){ &a };
    struct A *arr[2] = { &a, &b };
    struct A **pp = (struct A *[2]){ &b, &a };

    printf("%d %d %d\n", (*p)->m2, arr[0]->m2, arr[1]->m2);
    printf("%d %d\n", pp[0]->m2, pp[1]->m2);
    {
        struct A **q = &(struct A *){ &b };
        printf("%d\n", (*q)->m2);
    }
}

int main(void)
{
    unsized();
    sizes();
    nested();
    pointer_literals();
    return 0;
}
