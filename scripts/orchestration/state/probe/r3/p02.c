#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

struct S1 { int8_t a; };
struct S3 { int8_t a, b, c; };
struct S5 { int16_t a; int16_t b; int8_t c; };
struct S8 { int32_t a; int32_t b; };

static va_list aps[3];
static int calls;
static va_list *next_ap(void) { ++calls; return &aps[1]; }

static int32_t sum8(struct S8 s) { return s.a * 10 + s.b; }

static int32_t g1(int32_t n, ...)
{
    int32_t r = 0;
    int i = 0;
    va_start(aps[1], n);
    r += va_arg(*next_ap(), struct S8).a;
    r += va_arg(aps[1], struct S8).b * 100;
    r += sum8(va_arg(*next_ap(), struct S8)) * 10000;
    return r + calls * 1000000L;
}

static int32_t g2(int32_t n, ...)
{
    int32_t r = 0;
    int i = 0;
    struct S3 t3;
    struct S5 t5;
    struct S1 t1;
    va_start(aps[2], n);
    t3 = va_arg(aps[i + 2], struct S3);
    t1 = va_arg(aps[i++ + 2], struct S1);
    t5 = va_arg(aps[i + 1], struct S5);
    r = t3.a + t3.b * 10 + t3.c * 100 + t1.a * 1000 + t5.a * 10000L + t5.b * 100000L + t5.c * 1000000L;
    return r + i * 10000000L;
}

static int32_t g3(int32_t n, ...)
{
    int32_t r = 0;
    int k;
    calls = 0;
    va_start(aps[1], n);
    (void)va_arg(*next_ap(), struct S8);
    va_arg(*next_ap(), struct S8);
    r = va_arg(*next_ap(), struct S8).b;
    r += (int32_t)sizeof(va_arg(*next_ap(), struct S8));
    return r * 100 + calls;
}

int main(void)
{
    struct S8 a = {1, 2}, b = {3, 4}, c = {5, 6};
    struct S3 s3 = {1, 2, 3};
    struct S1 s1 = {7};
    struct S5 s5 = {8, 9, 10};
    calls = 0;
    printf("%ld\n", (long)g1(0L, a, b, c));
    printf("%ld\n", (long)g2(0L, s3, s1, s5));
    printf("%ld\n", (long)g3(0L, a, b, c));
    return 0;
}
