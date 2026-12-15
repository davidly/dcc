#include <stdint.h>
#include <stdio.h>

static int32_t gv = 100000L;

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

static uint32_t sf2(void)
{
    uint32_t h = 0;
    for (int8_t gv = -2; gv < 3; gv++)
        h = step(h, gv * 100000L);
    return h;
}

static uint32_t sf4(void)
{
    uint32_t h = 0;
    for (int8_t k = -2; k < 3; k++)
        h = step(h, k * 100000L);
    return h;
}

static uint32_t sf5(void)
{
    uint32_t h = 0;
    int8_t k;
    for (k = -2; k < 3; k++)
        h = step(h, k * 100000L);
    return h;
}

static uint32_t sf6(void)
{
    uint32_t h = 0;
    for (int8_t gv = -2; gv < 3; gv++)
        h = step(h, gv);
    return h;
}

int main(void)
{
    printf("%08lx\n", (unsigned long)sf2());
    printf("%08lx\n", (unsigned long)sf4());
    printf("%08lx\n", (unsigned long)sf5());
    printf("%08lx\n", (unsigned long)sf6());
    return 0;
}
