/* A step over a parameter `p[][n]` takes a whole row (BUG-415). */
#include <stdio.h>
#include <stdint.h>

struct pair { char c; int16_t v; };

static int second(int16_t *q) { return q[1]; }
static int next(int n, int16_t q[][n]) { return q[1][1]; }

static inline int after(int n, int16_t p[][n]) { return second((int16_t *)(p + 1)); }
static inline int length(int n, int16_t p[][n]) { return sizeof p[0] / sizeof(int16_t) * 10 + sizeof *p / sizeof **p; }

static void walk(int n, int16_t p[][n])
{
    int16_t *r;
    int16_t i;

    printf("%d %d %d %d\n", *p[1], **p, *(p[2] + 1), *(*(p + 1) + 1));
    printf("%d %d %d\n", second(*(p + 1)), next(n, p + 1), next(n, &p[1]));
    printf("%d %d %d\n", (p + 1)[1][2], (&p[1])[1][0], (1 + p)[0][3]);
    r = *p++;
    printf("%d %d", r[1], p[0][1]);
    r = *--p;
    printf(" %d\n", r[1]);
    p += 2;
    printf("%d", p[0][0]);
    p -= 1;
    printf(" %d %d %d\n", p[0][0], (int)(p + 1 - p), (int)(&p[-1] - &p[1]));
    --p;
    printf("%d %d\n", (n ? p + 1 : p)[0][1], (n, p)[1][1]);
    (*p)[1] = 51;
    *p[2] = 52;
    (*(p + 1))[2]++;
    for (i = 0; p[0][0] != 52; p++)
        ++i;
    printf("%d %d %d %d\n", p[-2][1], p[0][0], p[-1][2], i);
}

static int fields(uint8_t n, struct pair p[][n]) { return p[1]->v + (*p)->c + (p + 1)[0][1].v + (int)(&p[1][1] - p[1]); }
static int32_t longs(int n, int32_t p[][n]) { p++; return *p[0] + (*(p - 1))[1]; }
static int old(n, p) int n; volatile char p[][n]; { return **(p + 1) + *(p[1] + 1) + (int)sizeof p[0]; }

int main(void)
{
    static int16_t m[3][4] = { { 1, 2, 3, 4 }, { 11, 12, 13, 14 }, { 21, 22, 23, 24 } };
    static char c[2][5] = { { 1, 2, 3, 4, 5 }, { 6, 7, 8, 9, 10 } };
    static struct pair e[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
    static int32_t b[2][2] = { { 1, 70000 }, { 3, 4 } };

    printf("%d %d\n", after(4, m), length(4, m));
    walk(4, m);
    printf("%d %ld %d\n", fields(2, e), (long)longs(2, b), old(5, c));
    return 0;
}
