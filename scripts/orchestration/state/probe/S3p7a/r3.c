#include <stdint.h>
#include <stdio.h>

static uint8_t bytes[2] = { 1, 2 };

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

int main(void)
{
    printf("%d %d\n", blk_short(), fn_short());
    return 0;
}
