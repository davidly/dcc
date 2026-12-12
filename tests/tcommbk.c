/* Comma operands and ++/-- of block locals, beside the same code at function
 * scope: the value of (x, v) and of (v++, v) has the width and signedness of
 * the block local, so 16- and 32-bit compares and sums on it change if the
 * conversion is lost. */
#include <stdint.h>
#include <stdio.h>

static uint32_t wide[2] = { 0xaae49534UL, 5 };
static int16_t neg[2] = { 9029, -129 };
static uint8_t bytes[2] = { 1, 2 };

static int blk_short(void)
{
    int r = 0;
    int i;

    for (i = 0; i < 2; i++) {
        short b = (uint16_t)bytes[i] - 3;

        if (((int32_t)1) <= (1, b))
            r |= 1 << i;
        b += 1;
        if (((int32_t)1) <= (b, b))
            r |= 4 << i;
    }
    return r;
}

static int fn_short(void)
{
    int r = 0;
    int i;
    short b;

    for (i = 0; i < 2; i++) {
        b = (uint16_t)bytes[i] - 3;

        if (((int32_t)1) <= (1, b))
            r |= 1 << i;
        b += 1;
        if (((int32_t)1) <= (b, b))
            r |= 4 << i;
    }
    return r;
}

static int blk_ptr(void)
{
    int r = 0;
    {
        uint32_t *q = &wide[0];
        if ((((uint16_t)1), (*q)) > ((uint16_t)(~((uint16_t)1))))
            r = 1;
    }
    return r;
}

static int fn_ptr(void)
{
    int r = 0;
    uint32_t *q = &wide[0];
    if ((((uint16_t)1), (*q)) > ((uint16_t)(~((uint16_t)1))))
        r = 1;
    return r;
}

static int blk_cmp(void)
{
    int r = 0;
    {
        int16_t v = -2;
        uint16_t u = 65530;
        int8_t c = -100;

        if (((int32_t)5) > (1, v))
            r |= 1;
        if ((1, u) > (uint32_t)65000)
            r |= 2;
        if ((1, c) < neg[1] + 100)
            r |= 4;
        if (((uint32_t)1, v) > 0x7fffffffu)
            r |= 8;
        if ((int32_t)(v, u) + 10 > 65535)
            r |= 16;
    }
    return r;
}

static int fn_cmp(void)
{
    int r = 0;
    int16_t v = -2;
    uint16_t u = 65530;
    int8_t c = -100;

    if (((int32_t)5) > (1, v))
        r |= 1;
    if ((1, u) > (uint32_t)65000)
        r |= 2;
    if ((1, c) < neg[1] + 100)
        r |= 4;
    if (((uint32_t)1, v) > 0x7fffffffu)
        r |= 8;
    if ((int32_t)(v, u) + 10 > 65535)
        r |= 16;
    return r;
}

static uint32_t blk_inc(void)
{
    uint32_t h = 0;
    {
        uint8_t u = 254;
        int8_t s = 126;
        uint16_t w = 65534;
        int16_t t = -32767;
        int32_t x;

        u++;
        h = h * 31u + u;
        u++;
        h = h * 31u + u;
        s++;
        h = h * 31u + (uint32_t)(int32_t)s;
        s++;
        h = h * 31u + (uint32_t)(int32_t)s;
        w++;
        w++;
        h = h * 31u + w;
        t--;
        t--;
        h = h * 31u + (uint32_t)(int32_t)t;
        x = (u++, u);
        h = h * 31u + (uint32_t)x;
        x = (s--, s) * 1000L;
        h = h * 31u + (uint32_t)x;
        x = (--w, w) + 70000L;
        h = h * 31u + (uint32_t)x;
        x = (t++, t) - 70000L;
        h = h * 31u + (uint32_t)x;
        u += 250;
        s -= 100;
        w += 65530u;
        t += 32000;
        h = h * 31u + u + (uint32_t)(int32_t)s + w + (uint32_t)(int32_t)t;
    }
    return h;
}

static uint32_t fn_inc(void)
{
    uint32_t h = 0;
    uint8_t u = 254;
    int8_t s = 126;
    uint16_t w = 65534;
    int16_t t = -32767;
    int32_t x;

    u++;
    h = h * 31u + u;
    u++;
    h = h * 31u + u;
    s++;
    h = h * 31u + (uint32_t)(int32_t)s;
    s++;
    h = h * 31u + (uint32_t)(int32_t)s;
    w++;
    w++;
    h = h * 31u + w;
    t--;
    t--;
    h = h * 31u + (uint32_t)(int32_t)t;
    x = (u++, u);
    h = h * 31u + (uint32_t)x;
    x = (s--, s) * 1000L;
    h = h * 31u + (uint32_t)x;
    x = (--w, w) + 70000L;
    h = h * 31u + (uint32_t)x;
    x = (t++, t) - 70000L;
    h = h * 31u + (uint32_t)x;
    u += 250;
    s -= 100;
    w += 65530u;
    t += 32000;
    h = h * 31u + u + (uint32_t)(int32_t)s + w + (uint32_t)(int32_t)t;
    return h;
}

static uint32_t blk_loop(void)
{
    uint32_t h = 0;
    int n;

    for (n = 0; n < 3; n++) {
        uint8_t k = (uint8_t)(250 + n * 3);
        int16_t d = (int16_t)(-n * 10000);
        int32_t x;

        x = (k++, k) + (d--, d);
        h = h * 31u + (uint32_t)x;
        if ((k++, k) < 100)
            h += 1000u;
        if ((d, (int32_t)d) < -9999L)
            h += 2000u;
    }
    return h;
}

static uint32_t fn_loop(void)
{
    uint32_t h = 0;
    int n;
    uint8_t k;
    int16_t d;
    int32_t x;

    for (n = 0; n < 3; n++) {
        k = (uint8_t)(250 + n * 3);
        d = (int16_t)(-n * 10000);

        x = (k++, k) + (d--, d);
        h = h * 31u + (uint32_t)x;
        if ((k++, k) < 100)
            h += 1000u;
        if ((d, (int32_t)d) < -9999L)
            h += 2000u;
    }
    return h;
}

int main(void)
{
    int a;
    int b;
    uint32_t x;
    uint32_t y;

    a = blk_ptr();
    b = fn_ptr();
    printf("ptr %d %d same=%d\n", a, b, a == b);
    a = blk_short();
    b = fn_short();
    printf("short %d %d same=%d\n", a, b, a == b);
    a = blk_cmp();
    b = fn_cmp();
    printf("cmp %d %d same=%d\n", a, b, a == b);
    x = blk_inc();
    y = fn_inc();
    printf("inc %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_loop();
    y = fn_loop();
    printf("loop %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    return 0;
}
