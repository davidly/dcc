/* Block locals that hide a global, a parameter or an aggregate: the block
 * local's own type decides the width of every use, the variadic argument
 * promotion and the destination of a struct assigned from a call. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

struct record {
    int first;
    int second;
    int third;
};

static struct record item = { 11, 22, 33 };
static int32_t gv = 100000L;
static uint16_t gw = 65000;
static int8_t garr[4] = { 1, 2, 3, 4 };
static uint8_t bytes[2] = { 1, 2 };

static int shadow_short(int n)
{
    int r = 0;
    int i;

    for (i = 0; i < 2; i++) {
        short gv = (uint16_t)bytes[i] - 3;

        if (((int32_t)1) <= (1, gv))
            r |= 1 << i;
    }
    {
        short n = (uint16_t)bytes[0] - 3;

        if (((int32_t)1) <= (1, n))
            r |= 4;
        n += 1;
        if (((int32_t)1) <= (n, n))
            r |= 8;
    }
    if (n == 3)
        r |= 16;
    if (gv == 100000L)
        r |= 32;
    return r;
}

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

static void report(int tag, ...)
{
    va_list ap;
    int value;
    int marker;

    va_start(ap, tag);
    value = va_arg(ap, int);
    marker = va_arg(ap, int);
    va_end(ap);
    printf("%d %d %d\n", tag, value, marker);
}

static struct record collect(int tag, ...)
{
    va_list ap;
    struct record out;

    va_start(ap, tag);
    out.first = va_arg(ap, int);
    out.second = va_arg(ap, int);
    va_end(ap);
    out.third = tag;
    return out;
}

static struct record make(int a)
{
    struct record r;

    r.first = a;
    r.second = a * 2;
    r.third = a * 3;
    return r;
}

static uint32_t shadow_global(void)
{
    uint32_t h = 0;

    h = step(h, gv);
    {
        int8_t gv = -5;

        h = step(h, gv);
        h = step(h, gv * 1000L);
        if (gv < 0)
            h = step(h, 1);
        {
            uint16_t gv = 60000;

            h = step(h, gv + 1L);
            h = step(h, (int32_t)gv * 3);
            if (gv > 40000)
                h = step(h, 2);
        }
        h = step(h, gv - 1000L);
    }
    h = step(h, gv + 1);
    return h;
}

static uint32_t shadow_param(int32_t p)
{
    uint32_t h = 0;

    {
        uint8_t p = 200;

        h = step(h, p + 100);
        h = step(h, p << 1);
        if (p > 100)
            h = step(h, 3);
    }
    h = step(h, p);
    {
        int16_t p = -300;

        h = step(h, p * 2L);
        if (p < 0)
            h = step(h, 4);
    }
    return h;
}

static uint32_t shadow_array(void)
{
    uint32_t h = 0;

    h = step(h, garr[2]);
    {
        uint16_t garr = 65535;

        h = step(h, garr + 1L);
        h = step(h, (int32_t)garr);
        if ((int32_t)garr > 70000L)
            h = step(h, 5);
    }
    h = step(h, garr[3]);
    return h;
}

static uint32_t shadow_for(void)
{
    uint32_t h = 0;

    for (uint8_t gw = 250; gw != 4; gw++)
        h = step(h, gw);
    h = step(h, gw);
    return h;
}

static uint32_t shadow_struct(void)
{
    uint32_t h = 0;

    h = step(h, item.third);
    {
        signed char item = -7;

        report(0, item, 1234);
        h = step(h, item);
    }
    {
        unsigned char item = 249;
        struct record out;

        out = collect(9, item, 2345);
        printf("%d %d %d\n", out.first, out.second, out.third);
        h = step(h, out.first);
    }
    {
        struct record item;

        item = make(7);
        h = step(h, item.first);
        h = step(h, item.second);
        h = step(h, item.third);
        item = collect(4, 5, 6);
        h = step(h, item.first + item.second + item.third);
    }
    h = step(h, item.second);
    return h;
}

int main(void)
{
    printf("%08lx\n", (unsigned long)shadow_global());
    printf("%08lx\n", (unsigned long)shadow_param(70000L));
    printf("%08lx\n", (unsigned long)shadow_array());
    printf("%08lx\n", (unsigned long)shadow_for());
    printf("%08lx\n", (unsigned long)shadow_struct());
    printf("%d\n", shadow_short(3));
    return 0;
}
