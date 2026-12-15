#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct S8 { int32_t a; int32_t b; };
static va_list g;

static inline int32_t pk2(va_list ap) { return va_arg(ap, int32_t) + va_arg(ap, int32_t) * 10; }
static inline int32_t pk3(va_list ap, int32_t k) { int32_t r = 0; while (k-- > 0) r = r * 10 + va_arg(ap, int32_t); return r; }
static int32_t pks(va_list ap) { return va_arg(ap, struct S8).b + va_arg(ap, int32_t); }

static int32_t j1(int32_t n, ...)
{
    va_list ap, b, c;
    int32_t r = 0;
    va_start(ap, n);
    va_copy(b, ap);
    va_copy(c, ap);
    r += pk2(ap);
    r += pk3(b, 3) * 100;
    va_end(ap); va_end(b); va_end(c);
    va_start(g, n);
    r += pk2(g);
    va_end(g);
    return r;
}

int main(void)
{
    printf("%ld\n", (long)j1(0L, 1L, 2L, 3L));
    return 0;
}
