#include <stdint.h>
#include <stdio.h>

static int32_t gv = 100000L;
static uint16_t gw = 65000;

static uint32_t step(uint32_t h, int32_t v)
{
    return h * 31u + (uint32_t)v;
}

static uint32_t sf1(void)
{
    uint32_t h = 0;
    for (uint8_t gw = 250; gw != 4; gw++)
        h = step(h, gw);
    return h;
}

static uint32_t sf2(void)
{
    uint32_t h = 0;
    for (int8_t gv = -2; gv < 3; gv++)
        h = step(h, gv * 100000L);
    return h;
}

static uint32_t sf3(void)
{
    uint32_t h = 0;
    h = step(h, gw);
    return h;
}

int main(void)
{
    printf("%08lx\n", (unsigned long)sf1());
    printf("%08lx\n", (unsigned long)sf2());
    printf("%08lx\n", (unsigned long)sf3());
    return 0;
}
