#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct S8 { int32_t a; int32_t b; };
struct S3 { int8_t a, b, c; };
static va_list g;
static int calls;
static va_list *np(void) { ++calls; return &g; }
static int32_t sum8(struct S8 s) { return s.a * 10 + s.b; }

static struct S8 ret1(int32_t n, ...)
{
    va_start(g, n);
    return va_arg(g, struct S8);
}
static struct S3 ret3(int32_t n, ...)
{
    va_list ap;
    va_start(ap, n);
    (void)va_arg(ap, struct S3);
    return va_arg(ap, struct S3);
}
static struct S8 ret2(int32_t n, ...)
{
    va_list ap;
    va_start(ap, n);
    va_list *q = &ap;
    (void)va_arg(*q, struct S8);
    return va_arg(*q, struct S8);
}

static int32_t r1(int32_t n, ...)
{
    struct S8 x, arr[3];
    struct S8 *p = &arr[1];
    int32_t r;
    int i = 0;
    va_start(g, n);
    x = n ? va_arg(g, struct S8) : va_arg(*np(), struct S8);
    arr[i++] = va_arg(*np(), struct S8);
    *p = va_arg(g, struct S8);
    p[1] = (i, va_arg(g, struct S8));
    r = sum8(n ? va_arg(*np(), struct S8) : va_arg(g, struct S8));
    return r * 100000L + x.a * 10000 + arr[0].a * 1000 + arr[1].b * 100 + arr[2].a * 10 + i + calls * 1000000L;
}

int main(void)
{
    struct S8 a = {1, 2}, b = {3, 4}, c = {5, 6}, d = {7, 8}, e = {9, 1};
    struct S3 s3a = {1, 2, 3}, s3b = {4, 5, 6};
    struct S8 r;
    struct S3 r3;
    printf("%ld\n", (long)r1(1L, a, b, c, d, e));
    r = ret1(0L, d);
    printf("%ld %ld\n", (long)r.a, (long)r.b);
    r = ret2(0L, c, e);
    printf("%ld %ld\n", (long)r.a, (long)r.b);
    r3 = ret3(0L, s3a, s3b);
    printf("%d %d %d\n", r3.a, r3.b, r3.c);
    return 0;
}
