/* Check block-local declarations whose types are only known after deferred repair. */
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>

struct wide { int32_t m1; };
struct narrow { int16_t m1; };

static uint32_t va_first(const char *fmt, ...)
{
    va_list ap;
    uint32_t v;

    va_start(ap, fmt);
    v = (uint32_t)va_arg(ap, int32_t);
    va_end(ap);
    return v;
}

static uint32_t variadic_member(void)
{
    {
        struct wide s = { 1 };
        struct wide *h0 = &s;
        return va_first("l", ~h0->m1);
    }
}

static uint8_t flag_seen[4];

static uint8_t flag_store(int32_t unused, _Bool flag)
{
    flag_seen[flag & 1] = 1;
    return (uint8_t)unused;
}

static void bool_argument(void)
{
    {
        register int16_t t;
        t = (uint16_t)256;
        flag_store(1, t);
    }
}

static int8_t negative_compare(void)
{
    static uint32_t a[2] = { 0x8c011a2dUL, 255 };
    int8_t r = 69;

    {
        int32_t arr[2] = { 32767, 2 };
        if ((1 ? (1 ^ (*(arr + (a[1] & 1)))) : ((uint16_t)1)) <= (int32_t)-129)
            r = 1;
    }
    return r;
}

static int32_t sink[4];

static uint8_t narrow_compound(short x0)
{
    {
        int32_t *p = &sink[0];
        x0 += ((*(++p)) = 12);
    }
    return (uint8_t)x0;
}

static uint8_t narrow_unsigned(uint8_t x0)
{
    {
        int32_t *p = &sink[0];
        x0 -= ((*(++p)) = 1);
    }
    return x0;
}

int main(void)
{
    bool_argument();
    printf("%lx\n", (unsigned long)variadic_member());
    printf("%d %d\n", flag_seen[0], flag_seen[1]);
    printf("%d\n", negative_compare());
    printf("%d %d\n", narrow_compound(-1), narrow_unsigned(1));
    return 0;
}
