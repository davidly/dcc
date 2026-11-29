/* A comparison fused into its branch is read at the branch. When that
 * branch ends a regional plan's region, the end-of-region spills come
 * first, so a compare operand spilled to a slot must keep the slot through
 * the branch: g1's widened value shared a slot with l2's, and the spill of
 * l2 overwrote it before `(int16_t)l2 < g1` read it (clang-oracle-fuzz seed
 * 5004071 under DCC_MIR_PREFER_REGIONAL=1). */
#include <stdio.h>
#include <stdint.h>

int8_t g1 = 53;
uint8_t a0[8] = { 0, 69, 0, 8, 65, 255, 255, 0 };

static uint16_t below(void)
{
    uint32_t l1 = 9;
    uint32_t l2 = a0[1];

    if ((int16_t)l2 < g1)
        return 0;
    return l2 + l1;
}

static uint16_t nested(void)
{
    uint32_t l1 = 1;
    uint32_t l2 = a0[1];

    return (((int16_t)l2) < g1) ? 0 : (((uint16_t)1) ? l2 : l1);
}

static uint16_t not_branch(void)
{
    uint32_t l1 = 9;
    uint32_t l2 = a0[1];
    int16_t v = (int16_t)l2 - g1;

    if (!v)
        return 3;
    return l2 + l1;
}

int main(void)
{
    a0[1] = 1;
    printf("%u %u %u\n", below(), nested(), not_branch());
    a0[1] = 60;
    printf("%u %u %u\n", below(), nested(), not_branch());
    a0[1] = 53;
    printf("%u %u %u\n", below(), nested(), not_branch());
    return 0;
}
