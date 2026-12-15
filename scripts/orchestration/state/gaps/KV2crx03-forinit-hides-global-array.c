/* KV2crx03: a for-init scalar that hides a GLOBAL ARRAY of the same name.
 * The loop condition/step resolve to the global array, so the loop body never runs.
 *
 * clang:                       9 19 9 509
 * parent 7dcaa282 and bind/KV2 1495bfb9 (peep and nopeep):  4 4 4 4
 *
 * Not a KV2 regression (parent and head agree); a scalar BLOCK-local hiding the same
 * array is correct in both. It made ~80% of my first generated corpus SAME-WRONG.
 */
#include <stdio.h>
#include <stdint.h>

unsigned char m = (unsigned char)1u;
uint16_t y[2] = { 55, 72 };

static void pr(uint32_t v) { printf("%lu\n", (unsigned long)v); }
static uint8_t hb(uint8_t v) { v++; return (uint8_t)(v ^ 3); }

static uint32_t f0(void)
{
    uint32_t acc = 4U;
    for (unsigned char y = 0; y < 5; y++, acc += hb((uint8_t)m)) {
    }
    return acc;
}

static uint32_t f1(void)
{
    uint32_t acc = 4U;
    for (unsigned char y = 0; y < 5; y++, acc += 3) {
    }
    return acc;
}

static uint32_t f2(void)
{
    uint32_t acc = 4U;
    for (unsigned char y = 0; y < 5; y++) {
        acc += hb((uint8_t)m);
    }
    return acc;
}

static uint32_t f3(void)
{
    uint32_t acc = 4U;
    for (unsigned char y = 0; y < 5; y++, acc += hb((uint8_t)m)) {
        acc += 100;
    }
    return acc;
}

int main(void)
{
    pr(f0());
    pr(f1());
    pr(f2());
    pr(f3());
    return 0;
}
