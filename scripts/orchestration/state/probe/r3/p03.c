#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
#if INT_MAX > 32767
typedef double vaf;
#else
typedef float vaf;
#endif

static va_list g_ap;
static int calls;
static va_list *np(void) { ++calls; return &g_ap; }
typedef int32_t (*fp_t)(int32_t);
static int32_t dbl(int32_t x) { return x * 2; }
static int32_t trp(int32_t x) { return x * 3; }

static int32_t h1(int32_t n, ...)
{
    int32_t r = 0, i;
    va_start(g_ap, n);
    for (i = 0; i < n; i++)
        r += va_arg(g_ap, int32_t) * (i + 1);
    va_end(g_ap);
    return r;
}

static int32_t h2(int32_t n, ...)
{
    fp_t f; fp_t g;
    int32_t **pp;
    int32_t r;
    va_start(g_ap, n);
    f = va_arg(g_ap, fp_t);
    g = va_arg(*np(), fp_t);
    pp = va_arg(*np(), int32_t **);
    r = f(5) * 100 + g(7) + **pp;
    *va_arg(g_ap, int32_t *) = 99;
    r += (va_arg(*np(), fp_t))(1) * 10000;
    return r + calls * 100000L;
}

static int32_t h3(int32_t n, ...)
{
    int32_t r = 0;
    uint8_t b;
    int16_t s;
    uint16_t u;
    int32_t w;
    va_start(g_ap, n);
    b = (uint8_t)va_arg(*np(), int16_t);
    s = va_arg(g_ap, int16_t);
    u = va_arg(g_ap, uint16_t);
    w = va_arg(*np(), int32_t);
    r = b + s * 3 + u + w;
    return r + (int32_t)(uint8_t)va_arg(g_ap, int16_t) * 7;
}

static float h4(int32_t n, ...)
{
    float x, y;
    va_start(g_ap, n);
    x = (float)va_arg(*np(), vaf);
    y = (float)va_arg(g_ap, vaf);
    return x * 4.0f + y + (float)va_arg(*np(), vaf);
}

int main(void)
{
    int32_t t = 33, *pt = &t;
    int32_t u = 0;
    int16_t v = 1000;
    calls = 0;
    printf("%ld\n", (long)h1(4L, 1L, 2L, 3L, 4L));
    printf("%ld\n", (long)h2(0L, dbl, trp, &pt, &u, dbl));
    printf("%ld\n", (long)u);
    printf("%ld\n", (long)h3(0L, (int16_t)300, (int16_t)-5, (uint16_t)40000, (int32_t)70000, (int16_t)517));
    printf("%d\n", (int)h4(0L, (vaf)1.5, (vaf)2.5, (vaf)3.5));
    return 0;
}
