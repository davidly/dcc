/* Regression for Clang-oracle integer seed 2011803. */
/* Repeated pointer-plus-offset loads must preserve the live BC addend. */
#include <stdint.h>
#include <stdio.h>

static uint16_t a2[4] = { 1, 25272, 0xff31, 3 };
static uint16_t *gp0 = &a2[0];

static uint16_t t0_0(uint16_t x0);
static uint16_t t0_1(uint16_t x0);
static uint16_t (*tab0[2])(uint16_t) = { t0_0, t0_1 };

static uint16_t t0_0(uint16_t x0)
{
    return 1;
}

static uint16_t t0_1(uint16_t x0)
{
    unsigned short l1 = (uint16_t)1;
    (uint16_t)(x0 * 0);
    x0 = ((uint16_t)(((uint16_t)1) - gp0[((int32_t)65535) & 3]));
    return (uint16_t)(l1 + (*(gp0 + (3))));
}

static uint32_t f0(void)
{
    uint32_t l1 = (*tab0[1])(30156);
    return l1;
}

int main(void)
{
    printf("%u\n", (unsigned)f0());
    return 0;
}
