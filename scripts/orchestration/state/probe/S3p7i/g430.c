#include <stdint.h>
#include <stdio.h>

static int32_t gv = 100000L;

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

int main(void)
{
    uint32_t h = 0;

    for (int8_t gv = -2; gv < 3; gv++)
        h = step(h, gv);
    printf("%08lx\n", (unsigned long)h);
    return 0;
}
