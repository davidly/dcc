#include <stdint.h>
#include <stdio.h>

static uint32_t u32[4];
static int32_t s32[4];

static void blk(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        u32[i] = 0xf0f0f0f0UL + i;
        s32[i] = 0x10000L * (i + 1) + i;
    }
    {
        uint32_t *q = u32;
        int32_t *r = s32;
        short v = -3;

        q[0] ^= (unsigned short)1;
        *(q + 2) ^= (unsigned short)1;
        q[3] -= v;
        r[0] ^= v;
    }
    printf("%lx %lx %lx %lx\n", (unsigned long)u32[3], (unsigned long)(uint32_t)s32[0],
           (unsigned long)u32[0], (unsigned long)u32[1]);
}

static void fn(void)
{
    int i;
    uint32_t *q = u32;
    int32_t *r = s32;
    short v = -3;

    for (i = 0; i < 4; i++) {
        u32[i] = 0xf0f0f0f0UL + i;
        s32[i] = 0x10000L * (i + 1) + i;
    }
    q[0] ^= (unsigned short)1;
    *(q + 2) ^= (unsigned short)1;
    q[3] -= v;
    r[0] ^= v;
    printf("%lx %lx %lx %lx\n", (unsigned long)u32[3], (unsigned long)(uint32_t)s32[0],
           (unsigned long)u32[0], (unsigned long)u32[2]);
}

int main(void)
{
    blk();
    fn();
    return 0;
}
