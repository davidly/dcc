/* A block local of a narrow type used in a compare, a folded constant, a
 * comma operand, a sizeof or a float conversion, next to the same code at
 * function scope. Each pair must print the same answer, and every answer
 * depends on the local being sign- or zero-extended from its own width. */
#include <stdint.h>
#include <stdio.h>

static uint8_t bytes[2] = { 1, 2 };
static float result;
static uint32_t acc;

static uint32_t bits(float f)
{
    union { float f; uint32_t u; } value;
    value.f = f;
    return value.u;
}

static void mix(uint32_t v)
{
    acc = acc * 31u + v;
}

static int blk_short(void)
{
    int r = 0;
    {
        short b = (uint16_t)bytes[0] - 3;
        if (((int32_t)1) <= (1, b))
            r = 1;
    }
    return r;
}

static int fn_short(void)
{
    int r = 0;
    short b = (uint16_t)bytes[0] - 3;
    if (((int32_t)1) <= (1, b))
        r = 1;
    return r;
}

static int blk_cmp(void)
{
    int r = 0;
    {
        int8_t s = (int8_t)(bytes[0] - 3);
        uint8_t u = (uint8_t)(bytes[1] + 253);
        int16_t w = (int16_t)(s * 100);

        if (s < 0)
            r |= 1;
        if ((int32_t)u > 254)
            r |= 2;
        if (w < (int16_t)-100)
            r |= 4;
        if ((int32_t)s * 70000 < 0)
            r |= 8;
        if ((uint32_t)u + 1 == 256u)
            r |= 16;
        if ((uint32_t)s > 0x7fffffffu)
            r |= 32;
        if ((int32_t)w / 3 == -66)
            r |= 64;
    }
    return r;
}

static int fn_cmp(void)
{
    int r = 0;
    int8_t s = (int8_t)(bytes[0] - 3);
    uint8_t u = (uint8_t)(bytes[1] + 253);
    int16_t w = (int16_t)(s * 100);

    if (s < 0)
        r |= 1;
    if ((int32_t)u > 254)
        r |= 2;
    if (w < (int16_t)-100)
        r |= 4;
    if ((int32_t)s * 70000 < 0)
        r |= 8;
    if ((uint32_t)u + 1 == 256u)
        r |= 16;
    if ((uint32_t)s > 0x7fffffffu)
        r |= 32;
    if ((int32_t)w / 3 == -66)
        r |= 64;
    return r;
}

static uint32_t blk_wide(void)
{
    uint32_t h = 0;
    {
        int16_t a = -3;
        uint16_t b = 65000;
        int8_t c = -7;
        uint8_t d = 200;
        int32_t sa = a;
        uint32_t ub = b;

        h = h * 31u + (uint32_t)(int32_t)(a * 5L);
        h = h * 31u + (uint32_t)b * 3u;
        h = h * 31u + (uint32_t)(int32_t)(c * 1000L);
        h = h * 31u + (uint32_t)d * 70000u;
        h = h * 31u + (uint32_t)(sa * sa) + ub;
        h = h * 31u + (uint32_t)(a + (int32_t)d);
        h = h * 31u + (uint32_t)((int32_t)c - (int32_t)b);
    }
    return h;
}

static uint32_t fn_wide(void)
{
    uint32_t h = 0;
    int16_t a = -3;
    uint16_t b = 65000;
    int8_t c = -7;
    uint8_t d = 200;
    int32_t sa = a;
    uint32_t ub = b;

    h = h * 31u + (uint32_t)(int32_t)(a * 5L);
    h = h * 31u + (uint32_t)b * 3u;
    h = h * 31u + (uint32_t)(int32_t)(c * 1000L);
    h = h * 31u + (uint32_t)d * 70000u;
    h = h * 31u + (uint32_t)(sa * sa) + ub;
    h = h * 31u + (uint32_t)(a + (int32_t)d);
    h = h * 31u + (uint32_t)((int32_t)c - (int32_t)b);
    return h;
}

static int blk_sizeof(void)
{
    int r = 0;
    {
        int8_t a = 1;
        uint16_t b = 2;
        int32_t c = 3;

        r = (int)(sizeof(a) * 100 + sizeof(b) * 10 + sizeof(c));
        r += (int)sizeof((int32_t)a + b) * 1000;
    }
    return r;
}

static int fn_sizeof(void)
{
    int r = 0;
    int8_t a = 1;
    uint16_t b = 2;
    int32_t c = 3;

    r = (int)(sizeof(a) * 100 + sizeof(b) * 10 + sizeof(c));
    r += (int)sizeof((int32_t)a + b) * 1000;
    return r;
}

static uint32_t blk_float(void)
{
    uint32_t h = 0;
    {
        int16_t a = -3;
        uint8_t b = 3;
        int8_t c = -7;
        uint16_t d = 65000;

        result = a + 1.0f;
        h = h * 31u + bits(result);
        result = 1.0f;
        result += b;
        h = h * 31u + bits(result);
        result = c * 2.0f;
        h = h * 31u + bits(result);
        result = d - 64999.0f;
        h = h * 31u + bits(result);
        result = (float)a / 2.0f;
        h = h * 31u + bits(result);
    }
    return h;
}

static uint32_t fn_float(void)
{
    uint32_t h = 0;
    int16_t a = -3;
    uint8_t b = 3;
    int8_t c = -7;
    uint16_t d = 65000;

    result = a + 1.0f;
    h = h * 31u + bits(result);
    result = 1.0f;
    result += b;
    h = h * 31u + bits(result);
    result = c * 2.0f;
    h = h * 31u + bits(result);
    result = d - 64999.0f;
    h = h * 31u + bits(result);
    result = (float)a / 2.0f;
    h = h * 31u + bits(result);
    return h;
}

static uint32_t blk_loops(void)
{
    uint32_t h = 0;
    int8_t k;

    for (k = 0; k < 2; k++) {
        int16_t s = (int16_t)(k - 3);
        uint8_t u = (uint8_t)(k + 254);
        int8_t t = (int8_t)(k - 2);

        h = h * 31u + (uint32_t)(int32_t)s;
        h = h * 31u + (uint32_t)u;
        h = h * 31u + (uint32_t)(int32_t)t;
        if ((int32_t)s < (int32_t)t)
            h += 1000u;
        if ((uint32_t)u > (uint32_t)t)
            h += 2000u;
    }
    return h;
}

static uint32_t fn_loops(void)
{
    uint32_t h = 0;
    int8_t k;
    int16_t s;
    uint8_t u;
    int8_t t;

    for (k = 0; k < 2; k++) {
        s = (int16_t)(k - 3);
        u = (uint8_t)(k + 254);
        t = (int8_t)(k - 2);

        h = h * 31u + (uint32_t)(int32_t)s;
        h = h * 31u + (uint32_t)u;
        h = h * 31u + (uint32_t)(int32_t)t;
        if ((int32_t)s < (int32_t)t)
            h += 1000u;
        if ((uint32_t)u > (uint32_t)t)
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

    a = blk_short();
    b = fn_short();
    printf("short %d %d same=%d\n", a, b, a == b);
    a = blk_cmp();
    b = fn_cmp();
    printf("cmp %d %d same=%d\n", a, b, a == b);
    x = blk_wide();
    y = fn_wide();
    printf("wide %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    a = blk_sizeof();
    b = fn_sizeof();
    printf("sizeof %d %d same=%d\n", a, b, a == b);
    x = blk_float();
    y = fn_float();
    printf("float %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_loops();
    y = fn_loops();
    printf("loops %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    mix(x);
    mix(y);
    printf("acc %08lx\n", (unsigned long)acc);
    return 0;
}
