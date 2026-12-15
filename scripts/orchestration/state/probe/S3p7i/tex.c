#include <stdint.h>
#include <stdio.h>

static uint8_t bytes[2] = { 1, 2 };
int32_t sh = 7;

static int e1(void)
{
    int r = 0;
    for (int i = 0; i < 2; i++) {
        extern int32_t sh;
        short t = (uint16_t)bytes[i] - 3;

        if (((int32_t)1) <= (1, t))
            r |= 1 << i;
        if (sh == 7)
            r |= 4 << i;
    }
    return r;
}

static int e2(void)
{
    int r = 0;
    int i;

    for (i = 0; i < 2; i++) {
        short sh = (uint16_t)bytes[i] - 3;
        {
            extern int32_t sh;
            short t = (uint16_t)bytes[i] - 3;

            if (((int32_t)1) <= (1, t))
                r |= 1 << i;
            if (sh == 7)
                r |= 4 << i;
        }
        if (((int32_t)1) <= (1, sh))
            r |= 16 << i;
    }
    return r;
}

int main(void)
{
    printf("%d %d\n", e1(), e2());
    return 0;
}
