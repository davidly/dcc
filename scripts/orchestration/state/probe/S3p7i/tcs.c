#include <stdint.h>
#include <stdio.h>

static uint8_t bytes[2] = { 1, 2 };
static int16_t neg[2] = { 9029, -129 };

static int a1(void)
{
    int r = 0;
    {
        short b = (uint16_t)bytes[0] - 3;
        if (((int32_t)1) <= (1, b))
            r = 1;
    }
    return r;
}

static int a2(void)
{
    int r = 0;
    {
        int16_t v = (int16_t)(neg[1] + 100);
        if (((int32_t)5) > (1, v))
            r |= 1;
        if (((uint32_t)5) > (1, v))
            r |= 2;
        if ((1, v) < (int32_t)-10)
            r |= 4;
    }
    return r;
}

static int a3(void)
{
    int r = 0;
    {
        uint8_t u = (uint8_t)(bytes[1] + 253);
        if (((int32_t)-1) < (1, u))
            r |= 1;
        if ((1, u) > (int32_t)254)
            r |= 2;
        if (((long)(1, u)) + 1 == 256L)
            r |= 4;
    }
    return r;
}

static int a4(void)
{
    int r = 0;
    {
        int8_t c = (int8_t)(bytes[0] - 3);
        if (((uint32_t)1, c) > 0x7fffffffu)
            r |= 1;
        if ((c++, c) < 0)
            r |= 2;
        if (((int32_t)1) <= (c++, c))
            r |= 4;
        if ((int32_t)(c--, c) < -1L)
            r |= 8;
    }
    return r;
}

static int a5(void)
{
    int r = 0;
    {
        short b = (uint16_t)bytes[0] - 3;
        short d = (short)(neg[1] + bytes[1]);
        if (((int32_t)1) <= (b++, b))
            r |= 1;
        if (((int32_t)1) <= (d, b))
            r |= 2;
        if ((1, b) + 1L > 70000L)
            r |= 4;
        if (((int32_t)1) <= (1, d))
            r |= 8;
        if ((b -= 5, b) > 3L)
            r |= 16;
    }
    return r;
}

static int a6(void)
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

int main(void)
{
    printf("%d %d %d %d %d %d\n", a1(), a2(), a3(), a4(), a5(), a6());
    return 0;
}
