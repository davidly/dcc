#include <stdint.h>
#include <stdio.h>

static uint32_t blk(void)
{
    uint32_t r;
    {
        uint8_t v = 5;
        uint8_t *p = &v;
        uint8_t **pp = &p;
        uint32_t x;

        x = (**pp = 0x1ff5);
        r = x;
        x = (**pp += 0x1ff5);
        r = r * 31 + x;
    }
    return r;
}

static uint32_t fn(void)
{
    uint32_t r;
    uint8_t v = 5;
    uint8_t *p = &v;
    uint8_t **pp = &p;
    uint32_t x;

    x = (**pp = 0x1ff5);
    r = x;
    x = (**pp += 0x1ff5);
    r = r * 31 + x;
    return r;
}

int main(void)
{
    printf("%lx %lx\n", (unsigned long)blk(), (unsigned long)fn());
    return 0;
}
