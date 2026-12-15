#include <stdint.h>
#include <stdio.h>

struct S2 {
    int16_t m0;
    uint8_t m1;
    uint32_t m2[2];
    uint8_t m3;
};

static unsigned by_value_arg(x0, x1, x3)
    int32_t x0;
    struct S2 x1;
    unsigned short x3;
{
    return (unsigned)(x3 | 1) + x1.m1 + (unsigned)x0;
}

static unsigned blk(void)
{
    unsigned r;
    {
        struct S2 *p = &(struct S2){ 7305, 3, { 1, 2 }, 9 };
        r = by_value_arg(1L, (*p), 4);
    }
    return r;
}

static unsigned fn(void)
{
    struct S2 *p = &(struct S2){ 7305, 3, { 1, 2 }, 9 };

    return by_value_arg(1L, (*p), 4);
}

int main(void)
{
    printf("%u %u\n", blk(), fn());
    return 0;
}
