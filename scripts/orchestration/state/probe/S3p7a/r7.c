#include <stdint.h>
#include <stdio.h>

union U0 {
    int8_t m0[2];
    uint32_t m2;
};
static union U0 u1[2] = { { { 3, 4 } }, { { 5, 6 } } };
static int g[8];
static unsigned gk = 3;

int main(void)
{
    {
        uint16_t *u1 = (uint16_t[4]){ 27700, 0x8000, 0, 5 };
        u1[gk & 3] += 1;
        g[0] = *(u1 + 3);
        g[1] = u1[3];
    }
    printf("%d %d\n", g[0], g[1]);
    return 0;
}
