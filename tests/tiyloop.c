/* Regression for Clang-oracle integer seed 2009757. */
/* Retain the reduced frame layout and EXX-using call. The seven-step
 * update must preserve the loop back edge when cached in IY. */
#include <stdint.h>
#include <stdio.h>

struct S0 {
    int8_t m0;
    int8_t m1;
    int32_t m2;
};
uint8_t a0[8] = { 129, 144, 254, 100, 15, 0, 76, 253 };
int16_t a1[8] = { 255, -32768, -1, 100, -1, 2, 255, 21930 };
int16_t a5[4][4] = { { 232, 257, 22, -106 }, { -1, 1, 1000, 0 }, { -120, -32767, 32767, 32339 }, { 257, 32767, -3, 1 } };
uint8_t ab0[260] = {8, 1, 128, 1};
static uint8_t *gp0 = &ab0[75];
static struct S0 s2[4] = { { -24, 69, 255 }, { 63, 0, (-2147483647 - 1) }, { -1, -2, 852156941 }, { 2, -24, 15 } };

static uint32_t t0_0(int32_t x0, uint8_t x1)
{
    unsigned char i1 = 0;
    int32_t i3 = 0;
    return (uint16_t)1;
}

static uint32_t f2(void)
{
    int8_t l1 = 1;
    uint16_t l2 = (uint16_t)1;
    unsigned short l3 = (uint16_t)1;
    uint32_t l4 = (uint32_t)1;
    uint8_t l5 = ((uint32_t)1) - gp0[1];
    int16_t *p6 = &a1[2];
    short i8 = 0;
    int32_t n9 = 0;
    uint32_t d10 = 0;
    short d11 = 0;
    int8_t d12 = 0;
    uint32_t n13 = 0;
    int32_t d15 = 0;
    unsigned char n16 = 0;
    int16_t i18 = 0;
    uint32_t n19 = 0;
    n9 = (3 + 38);
    for (i8 = 3; i8 < n9; i8 = (i8 + 7)) {
        p6[1] ^= ((int32_t)1);
    }
    (t0_0(s2[0].m0, ((int32_t)-3)) << (a5[1][3] & 31)) > (*gp0);
    return (uint16_t)1;
}


int main(void)
{
    unsigned result = f2();
    printf("%u %d\n", result, (int)a1[3]);
    return 0;
}
