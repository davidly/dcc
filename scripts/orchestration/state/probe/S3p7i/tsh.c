#include <stdint.h>
#include <stdio.h>

static uint8_t bytes[2] = { 1, 2 };
int32_t sh = 7;
uint16_t *shp;
uint32_t shw[2] = { 0x12345678UL, 0x9abcdef0UL };

static int s1(void)
{
    int r = 0;
    {
        short sh = (uint16_t)bytes[0] - 3;
        if (((int32_t)1) <= (1, sh))
            r |= 1;
        if ((int32_t)sh < 0)
            r |= 2;
    }
    if (sh == 7)
        r |= 4;
    return r;
}

static int s2(void)
{
    int r = 0;
    extern int32_t sh;
    {
        short sh = (uint16_t)bytes[0] - 3;
        {
            extern int32_t sh;
            if (((int32_t)1) <= (1, sh))
                r |= 1;
        }
        if (((int32_t)1) <= (1, sh))
            r |= 2;
    }
    return r;
}

static int s3(void)
{
    int r = 0;
    for (int i = 0; i < 2; i++) {
        short sh = (uint16_t)bytes[i] - 3;
        if (((int32_t)1) <= (1, sh))
            r |= 1 << i;
    }
    return r;
}

static int s4(int n)
{
    int r = 0;
    {
        short n = (uint16_t)bytes[0] - 3;
        if (((int32_t)1) <= (1, n))
            r |= 1;
        n += 1;
        if (((int32_t)1) <= (n, n))
            r |= 2;
    }
    if (n == 3)
        r |= 4;
    return r;
}

int main(void)
{
    printf("%d %d %d %d\n", s1(), s2(), s3(), s4(3));
    return 0;
}
