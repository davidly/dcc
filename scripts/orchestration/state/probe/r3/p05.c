#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

static int32_t take(va_list *q)
{
    return va_arg(*q, int32_t);
}

static int32_t m1(int32_t n, ...)
{
    va_list ap;
    va_list *q = &ap;
    int32_t a, b, c, d, e, f;
    va_start(ap, n);
    a = va_arg(ap, int32_t);
    b = va_arg(*q, int32_t);
    c = va_arg(ap, int32_t);
    d = take(q);
    e = va_arg(ap, int32_t);
    f = va_arg(*q, int32_t);
    va_end(ap);
    return a * 100000L + b * 10000 + c * 1000 + d * 100 + e * 10 + f;
}

static int32_t m2(int32_t n, ...)
{
    va_list ap, ap2;
    va_list *q = &ap2;
    int32_t a, b, c, d;
    va_start(ap, n);
    va_copy(*q, ap);
    a = va_arg(ap, int32_t);
    b = va_arg(*q, int32_t);
    va_copy(ap, ap2);
    c = va_arg(ap, int32_t);
    d = va_arg(ap2, int32_t);
    va_end(ap);
    return a * 1000 + b * 100 + c * 10 + d;
}

static int32_t m3(int32_t n, ...)
{
    int32_t r = 0, i;
    va_list ap;
    va_list *q = &ap;
    va_start(ap, n);
    for (i = 0; i < n; i++) {
        r += va_arg(*q, int32_t);
        r += va_arg(ap, int32_t) * 10;
    }
    return r;
}

static int32_t m4(int32_t n, ...)
{
    static va_list sap;
    int32_t a, b, c;
    va_start(sap, n);
    a = va_arg(sap, int32_t);
    b = va_arg(sap, int32_t);
    c = va_arg(sap, int32_t);
    return a * 100 + b * 10 + c;
}

int main(void)
{
    printf("%ld\n", (long)m1(0L, 1L, 2L, 3L, 4L, 5L, 6L));
    printf("%ld\n", (long)m2(0L, 1L, 2L, 3L, 4L));
    printf("%ld\n", (long)m3(2L, 1L, 2L, 3L, 4L));
    printf("%ld\n", (long)m4(2L, 1L, 2L, 3L, 4L));
    return 0;
}
