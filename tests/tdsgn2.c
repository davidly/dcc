/* Chained designators at the top level of a local struct array initializer
 * (BUG-102): `[i].m`, `[i].m[j]` and `[i].m.n[j]`, mixed with positional
 * entries, overwriting an earlier entry, a designator that moves backwards,
 * zero fill, an omitted array extent, and the same forms on static locals. */
#include <stdio.h>
#include <stdint.h>

struct P { int32_t a; int32_t b; };
struct Q { int16_t t; struct P p[3]; int16_t arr[3]; };
struct R { int8_t k; struct Q q; };

static void dump(const char *n, const struct P *v, int c)
{
    int i;
    printf("%s:", n);
    for (i = 0; i < c; i++) printf(" %d/%d", (int)v[i].a, (int)v[i].b);
    printf("\n");
}

static void show(const char *tag, const struct Q *q, const struct R *r)
{
    int i;

    for (i = 0; i < 2; i++) {
        printf("%s q%d %d: ", tag, i, (int)q[i].t);
        dump("p", q[i].p, 3);
        printf("%d %d %d\n", (int)q[i].arr[0], (int)q[i].arr[1], (int)q[i].arr[2]);
    }
    for (i = 0; i < 2; i++) {
        printf("%s r%d %d %d: ", tag, i, (int)r[i].k, (int)r[i].q.t);
        dump("p", r[i].q.p, 3);
        printf("%d %d %d\n", (int)r[i].q.arr[0], (int)r[i].q.arr[1], (int)r[i].q.arr[2]);
    }
}

static void statics(void)
{
    static struct P v1[3] = { [1].b = 8, [2].a = 5 };
    static struct P v2[4] = { {1, 2}, [2].a = 7, [1].b = 3, [2].b = 9 };
    static struct P v3[] = { [1].b = 4, [3].a = 5 };
    static struct Q q[2] = { [1].p[2].b = 4, [0].arr[1] = 3, [1].t = 2, [0].p[1] = {5, 6} };
    static struct R r[2] = { [1].q.p[1].a = 3, [1].q.arr[2] = 4, [0].k = 1 };

    dump("s1", v1, 3);
    dump("s2", v2, 4);
    printf("sn3 %d\n", (int)(sizeof v3 / sizeof v3[0]));
    dump("s3", v3, 4);
    show("s", q, r);
}

int main(void)
{
    int16_t z = 4;
    struct P v1[3] = { [1].b = 8, [2].a = 5 };
    struct P v2[4] = { {1, 2}, [2].a = 7, [1].b = 3, [2].b = 9 };
    struct P v3[3] = { [2].a = 1, [0].b = 2, [2].a = 6 };
    struct P v4[3] = { {1, 2}, {3, 4}, [1].a = 9 };
    struct P v5[] = { [1].b = z, [3].a = z + 1 };
    struct P v6[3] = { [0].a = 1, [1] = {5, 6}, [1].b = 7 };
    struct Q q[2] = { [1].p[2].b = 4, [0].arr[1] = 3, [1].t = 2, [0].p[1] = {5, 6} };
    struct R r[2] = { [1].q.p[1].a = 3, [1].q.arr[2] = 4, [0].k = 1 };

    dump("v1", v1, 3);
    dump("v2", v2, 4);
    dump("v3", v3, 3);
    dump("v4", v4, 3);
    printf("n5 %d\n", (int)(sizeof v5 / sizeof v5[0]));
    dump("v5", v5, 4);
    dump("v6", v6, 3);
    show("l", q, r);
    statics();
    return 0;
}
