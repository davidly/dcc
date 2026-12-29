/* BUG-358: `p += k` and `p -= k` with a 32-bit k. */
#include <stdint.h>
#include <stdio.h>

struct S { int16_t *m; int8_t *b; struct S *n; int32_t k; };

static int16_t a[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
static int8_t b[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
static int32_t l[6] = { 0, 10, 20, 30, 40, 50 };
static struct S s[4];
static int16_t *g = a;
static int32_t gk = 3;

static int far(int32_t k)
{
    int8_t pad[200];
    int16_t *p = a;

    pad[0] = 1;
    p += k;
    p -= pad[0] * 1L;
    return *p + pad[0];
}

int main(void)
{
    int16_t *p = a + 2, *v[2] = { a, a + 5 }, **pp = &v[1];
    int8_t *c = b + 4;
    int32_t *q = l + 1, k = 2;
    uint32_t u = 3;
    struct S *t = s;
    int16_t i = 1;

    p += k;
    printf("%d\n", *p);
    p -= 1L;
    p += u;
    printf("%d\n", *p);
    c -= k;
    c += u;
    printf("%d\n", *c);
    q += k * 2 - 1;
    printf("%ld\n", (long)*q);
    g += gk;
    g -= -k;
    printf("%d\n", *g);
    s[0].m = a;
    s[0].b = b;
    s[0].k = 4;
    t->m += t->k;
    s[0].b += s[0].k + 1;
    printf("%d %d\n", *t->m, *s[0].b);
    v[i] += k;
    *pp -= 1L;
    printf("%d\n", *v[1]);
    t += k;
    printf("%d\n", (int)(t - s));
    {
        int16_t *w = a;
        int32_t j = 7;

        w += j;
        w -= u;
        printf("%d %d\n", *w, far(j));
    }
    return 0;
}
