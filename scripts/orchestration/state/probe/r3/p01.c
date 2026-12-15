#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>

static va_list aps[3];
static int calls;
static va_list g_ap;
struct H { int16_t k; va_list ap; };
static struct H hs[2];
static struct H *cur_h(void) { ++calls; return &hs[1]; }
static va_list *next_ap(void) { ++calls; return &aps[1]; }

static int32_t f1(int32_t n, ...)
{
    int32_t a, b;
    va_start(aps[1], n);
    a = va_arg(*next_ap(), int32_t);
    b = va_arg(*next_ap(), int32_t);
    va_end(*next_ap());
    return a * 1000 + b * 10 + calls;
}

static int32_t f2(int32_t n, ...)
{
    int32_t a, b, c;
    int i = 0;
    va_start(aps[0], n);
    va_copy(aps[1], aps[0]);
    va_copy(aps[2], aps[0]);
    a = va_arg(aps[i++], int32_t);
    b = va_arg(aps[i++], int32_t);
    c = va_arg(aps[i++], int32_t);
    return a * 100 + b * 10 + c + i * 1000;
}

static int32_t f3(int32_t n, ...)
{
    int32_t a, b;
    calls = 0;
    va_start(cur_h()->ap, n);
    a = va_arg(cur_h()->ap, int32_t);
    b = va_arg(cur_h()->ap, int32_t);
    return a * 100 + b + calls * 10000;
}

static int32_t f4(int32_t n, ...)
{
    int32_t a;
    int i = 0, j = 0;
    va_start(aps[0], n);
    va_copy(aps[1], aps[0]);
    va_copy(aps[2], aps[1]);
    va_copy(aps[++i], aps[j++]);
    a = va_arg(aps[1], int32_t) * 100 + va_arg(aps[2], int32_t);
    return a * 100 + i * 10 + j;
}

int main(void)
{
    calls = 0;
    printf("%ld\n", (long)f1(5L, 7L, 9L));
    printf("%ld\n", (long)f2(5L, 1L, 2L, 3L));
    printf("%ld\n", (long)f3(5L, 4L, 6L));
    printf("%ld\n", (long)f4(5L, 4L, 6L));
    return 0;
}
