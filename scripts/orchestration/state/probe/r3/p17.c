#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct H { int16_t k; va_list ap; };
static va_list g;
static int32_t gl = 100;
static uint32_t gu = 7;
static char buf[32];

#define BODY(C, START) \
    int32_t l = 5, m; uint32_t u = 9; char *p = buf; int16_t sh = 3; int i; \
    START; \
    l = l + va_arg(C, int32_t); \
    l = va_arg(C, int32_t) + l; \
    l += va_arg(C, int32_t); \
    l -= va_arg(C, int32_t); \
    l *= va_arg(C, int16_t); \
    l <<= va_arg(C, int16_t); \
    u ^= va_arg(C, uint32_t); \
    u = u + va_arg(C, uint32_t); \
    gl += va_arg(C, int32_t); \
    gu = gu * 3 + va_arg(C, uint32_t); \
    m = -va_arg(C, int32_t); \
    m += ~va_arg(C, int32_t); \
    m += !va_arg(C, int32_t); \
    if (va_arg(C, int32_t)) m += 1000; \
    if (!va_arg(C, int32_t)) m += 2000; \
    while (va_arg(C, int32_t) > 0) m += 10; \
    for (i = va_arg(C, int16_t); i > 0; i--) *p++ = (char)va_arg(C, int16_t); \
    *p++ = (char)va_arg(C, int32_t); \
    *p = 0; \
    p += va_arg(C, int16_t); \
    sh = sh << va_arg(C, int16_t); \
    printf("%ld %lu %ld %ld %lu %d %d %s\n", (long)l, (unsigned long)u, (long)gl, (long)m, (unsigned long)gu, (int)(p - buf), (int)sh, buf); \
    return l;

static int32_t d1(int32_t n, ...) { va_list ap; BODY(ap, va_start(ap, n)) }
static int32_t d2(int32_t n, ...) { BODY(g, va_start(g, n)) }
static int32_t d3(int32_t n, ...) { va_list ap; va_list *q = &ap; BODY(*q, va_start(*q, n)) }
static int32_t d4(int32_t n, ...) { struct H h; BODY(h.ap, va_start(h.ap, n)) }
static int32_t d5(int32_t n, ...) { va_list a[2]; int j = 1; BODY(a[j], va_start(a[j], n)) }

#define ARGS 0L, 11L, 12L, 13L, 14L, (int16_t)3, (int16_t)2, 0xF0F0F0UL, 70000UL, 55L, 66UL, 4L, 5L, 6L, \
    0L, 1L, \
    3L, 2L, 0L, \
    (int16_t)3, (int16_t)65, (int16_t)66, (int16_t)67, 68L, \
    (int16_t)2, (int16_t)1

int main(void)
{
    d1(ARGS); gl = 100; gu = 7;
    d2(ARGS); gl = 100; gu = 7;
    d3(ARGS); gl = 100; gu = 7;
    d4(ARGS); gl = 100; gu = 7;
    d5(ARGS);
    return 0;
}
