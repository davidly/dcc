#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct S8 { int32_t a; int32_t b; };

static int32_t w1(int32_t n, ...)
{
    va_list a, b, c;
    int32_t x, y, z, u;
    va_start(a, n);
    va_copy(b, a);
    x = va_arg(b, int32_t);
    y = va_arg(a, int32_t);
    va_copy(c, b);
    z = va_arg(c, int32_t);
    u = va_arg(b, int32_t);
    va_end(a); va_end(b); va_end(c);
    return x * 1000 + y * 100 + z * 10 + u;
}

static int32_t w2(int32_t n, ...)
{
    va_list a, b;
    int32_t r = 0;
    int i;
    struct S8 s;
    va_start(a, n);
    for (i = 0; i < n; i++) {
        s = va_arg(a, struct S8);
        va_copy(b, a);
        r += s.a * 10 + va_arg(b, int32_t);
        r += va_arg(a, int32_t) * 100;
        va_copy(a, b);
        (void)va_arg(a, int32_t);
        (void)va_arg(a, int32_t);
        va_end(b);
    }
    va_end(a);
    return r;
}

static int32_t w3(va_list ap, int32_t n)
{
    va_list b;
    int32_t r = 0;
    va_copy(b, ap);
    r += va_arg(ap, int32_t);
    r += va_arg(b, int32_t) * 10;
    r += va_arg(ap, struct S8).b * 100;
    r += va_arg(b, int32_t) * 1000;
    return r;
}
static int32_t w4(int32_t n, ...)
{
    va_list ap;
    int32_t r;
    va_start(ap, n);
    r = w3(ap, n);
    r = r * 10 + va_arg(ap, int32_t);
    va_end(ap);
    return r;
}

int main(void)
{
    struct S8 a = {1, 2}, b = {3, 4};
    printf("%ld\n", (long)w1(0L, 1L, 2L, 3L));
    printf("%ld\n", (long)w2(2L, a, 5L, 6L, 7L, b, 8L, 9L, 10L));
    printf("%ld\n", (long)w4(0L, 1L, a, 7L));
    return 0;
}
