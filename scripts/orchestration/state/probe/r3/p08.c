#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>

struct T { int8_t c; int16_t arr[3]; int32_t *p; float f; struct { int8_t x, y; } in; unsigned bf : 3; };
static va_list g;
static va_list *np(void) { static int k; ++k; return &g; }

static int32_t q1(int32_t n, ...)
{
    int32_t r = 0;
    int32_t v = 0;
    va_start(g, n);
    r += va_arg(*np(), struct T).c;
    r += va_arg(g, struct T).arr[2] * 10;
    r += *va_arg(*np(), struct T).p * 100;
    r += (int32_t)(va_arg(g, struct T).f * 2.0f) * 1000;
    r += va_arg(*np(), struct T).in.y * 10000L;
    r += va_arg(g, struct T).bf * 100000L;
    return r;
}

static int32_t q2(int32_t n, ...)
{
    int32_t r = 0, x;
    va_start(g, n);
    r += va_arg(g, int32_t) ? va_arg(*np(), int32_t) : va_arg(g, int32_t) * 10;
    r += va_arg(g, int32_t) ? va_arg(*np(), int32_t) : va_arg(g, int32_t) * 10;
    r = r * 100 + (va_arg(*np(), int32_t) && va_arg(g, int32_t));
    r = r * 10 + (va_arg(g, int32_t) || va_arg(*np(), int32_t));
    x = va_arg(g, int32_t);
    switch (va_arg(*np(), int32_t)) { case 5: r = r * 10 + 5; break; default: r = r * 10 + 9; }
    while (va_arg(g, int32_t) != 0) r++;
    return r + x;
}

int main(void)
{
    int32_t k = 7;
    struct T t1 = {1, {2, 3, 4}, &k, 1.5f, {5, 6}, 5};
    struct T t2 = {10, {20, 30, 40}, &k, 2.5f, {50, 60}, 6};
    struct T t3 = {11, {21, 31, 41}, &k, 3.5f, {51, 61}, 7};
    struct T t4 = {12, {22, 32, 42}, &k, 4.5f, {52, 62}, 3};
    struct T t5 = {13, {23, 33, 43}, &k, 5.5f, {53, 63}, 2};
    struct T t6 = {14, {24, 34, 44}, &k, 6.5f, {54, 64}, 1};
    printf("%ld\n", (long)q1(0L, t1, t2, t3, t4, t5, t6));
    printf("%ld\n", (long)q2(0L, 0L, 3L, 0L, 4L, 1L, 6L, 0L, 1L, 2L, 5L, 1L, 1L, 0L));
    return 0;
}
