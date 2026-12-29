/* The frame slot that holds the address of a variable length array may be out of
 * reach of an index register offset (BUG-326). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct P { int8_t a[11]; };

static int sum(const void *p, int n)
{
    const int8_t *b = p;
    int s = 0;

    while (n--)
        s += *b++;
    return s;
}

static void copy(int n, int k)
{
    struct P a0[3], m0[2][5];
    struct P a[n], m[k][5];

    memset(a0, 1, sizeof a0);
    memset(m0, 2, sizeof m0);
    memcpy(a, a0, sizeof a0);
    memcpy(m, m0, sizeof m0);
    printf("%d %d", sum(a, (int)sizeof a), sum(m, (int)sizeof m));
    a[1].a[2] = 5;
    m[1][4].a[10] = 7;
    printf(" %d %d\n", sum(&a[1], 11), sum(m[1] + 4, 11));
}

static void words(int n)
{
    int32_t far[60];
    int16_t w[n];
    int32_t d[n];

    memset(far, 0, sizeof far);
    memset(w, 0, sizeof w);
    memset(d, 1, sizeof d);
    far[59] = 9;
    w[n - 1] = 300;
    printf("%d %ld %ld\n", w[n - 1] + w[0], (long)d[n - 1], (long)far[59]);
}

int main(void)
{
    copy(3, 2);
    words(5);
    return 0;
}
