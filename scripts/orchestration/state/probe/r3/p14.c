#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
#if INT_MAX > 32767
typedef double vaf;
#else
typedef float vaf;
#endif

struct S8 { int32_t a; int32_t b; };
struct S3 { int8_t a, b, c; };
struct H { int16_t k; va_list ap; };
static va_list g;
static va_list *np(void) { return &g; }

static int32_t f5(int16_t a, struct S8 s, float f, int32_t l, struct S3 t)
{
    return a * 1 + s.a * 10 + s.b * 100 + (int32_t)(f * 2.0f) * 1000 + l * 10000 + t.c * 100000L;
}

static int32_t vf(int32_t n, ...)
{
    va_list ap;
    struct S8 s;
    int32_t r;
    va_start(ap, n);
    s = va_arg(ap, struct S8);
    r = s.a + va_arg(ap, int32_t) * 10;
    va_end(ap);
    return r;
}

static int32_t k1(int32_t n, ...)
{
    struct H h;
    int32_t r = 0;
    va_start(g, n);
    r += f5(va_arg(*np(), int16_t), va_arg(g, struct S8), (float)va_arg(*np(), vaf), va_arg(g, int32_t), va_arg(*np(), struct S3));
    return r;
}
static int32_t k2(int32_t n, ...)
{
    struct H h;
    int32_t r = 0;
    va_start(h.ap, n);
    r += f5((int16_t)va_arg(h.ap, int16_t), va_arg(h.ap, struct S8), (float)va_arg(h.ap, vaf), va_arg(h.ap, int32_t), va_arg(h.ap, struct S3));
    return r;
}
static int32_t k3(int32_t n, ...)
{
    va_list aps[2];
    int i = 1;
    int32_t r = 0;
    va_start(aps[i], n);
    r += vf(0L, va_arg(aps[i], struct S8), va_arg(aps[i], int32_t));
    return r;
}

int main(void)
{
    struct S8 s = {3, 4};
    struct S3 t = {1, 2, 3};
    printf("%ld\n", (long)k1(0L, (int16_t)5, s, (vaf)1.5, 9L, t));
    printf("%ld\n", (long)k2(0L, (int16_t)5, s, (vaf)1.5, 9L, t));
    printf("%ld\n", (long)k3(0L, s, 9L));
    return 0;
}
