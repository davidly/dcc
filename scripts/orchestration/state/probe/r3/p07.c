#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct HH { int16_t k; va_list aps[2]; };
struct G { struct HH h[2]; };
static va_list g2[2][2];
static struct G gg;
static int cnt;
static int ix(int v) { ++cnt; return v; }

static int32_t n1(int32_t n, ...)
{
    va_list loc[2][3];
    struct HH hh[2];
    struct HH *ph = hh;
    va_list (*pa)[3] = loc;
    int32_t a, b, c, d, e, f;
    cnt = 0;
    va_start(loc[1][2], n);
    a = va_arg(loc[ix(1)][ix(2)], int32_t);
    va_start(g2[1][0], n);
    b = va_arg(g2[ix(1)][ix(0)], int32_t);
    va_start(gg.h[1].aps[1], n);
    c = va_arg(gg.h[ix(1)].aps[ix(1)], int32_t);
    d = va_arg(gg.h[1].aps[1], int32_t);
    va_start(ph[1].aps[0], n);
    e = va_arg(ph[ix(1)].aps[ix(0)], int32_t);
    va_start((*pa)[1], n);
    f = va_arg((*pa)[ix(1)], int32_t);
    return a * 100000L + b * 10000 + c * 1000 + d * 100 + e * 10 + f + cnt * 1000000L;
}

int main(void)
{
    printf("%ld\n", (long)n1(0L, 1L, 2L, 3L));
    return 0;
}
