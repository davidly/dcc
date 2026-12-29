/* BUG-336, BUG-348: the difference of pointers read through, or stepped from, a row. */
#include <stdint.h>
#include <stdio.h>

struct P { int8_t a[6]; };
struct Q { int32_t x; int8_t y; };

static struct P g[4];
static struct P *t[2] = { g, g + 2 };
static struct P *t2[2][2] = { { g, g + 1 }, { g + 2, g + 3 } };
static struct Q h[5];
static int8_t m[2][2];
static int16_t n[3][4];
static int32_t l[2][3][2];

int main(void)
{
    struct P *(*r)[2] = &t;
    struct P *(*s)[2] = t2;
    struct Q *k[3] = { h + 1, h + 4, h };
    struct Q *(*e)[3] = &k;
    int16_t i = 1;

    printf("%d %d\n", (int)((*r)[1] - g), (int)(g - (*r)[1]));
    printf("%d %d\n", (int)(s[1][1] - g), (int)(*s[1] - *s[0]));
    printf("%d %d\n", (int)((*e)[1] - (*e)[0]), (int)((*e)[i] - h));
    printf("%d %d\n", (int)(((&m[1])[0] + 1) - (int8_t *)m), (int)((*(&m[1]) + 1) - &m[0][0]));
    printf("%d %d\n", (int)(((&n[1])[0] + 1) - &n[0][0]), (int)((*(&n[2]) + i) - n[0]));
    printf("%d %d\n", (int)(((&l[1])[0][1] + 1) - &l[0][0][0]), (int)((l[1] + 1) - l[0]));
    printf("%d %d\n", (int)(&n[2] - n), (int)(n + 3 - &n[i]));
    return 0;
}
