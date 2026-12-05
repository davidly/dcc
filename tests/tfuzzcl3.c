/* Regressions from clang-oracle seeds 11451, 12231, 13092, 14009, 14113,
 * 14466, 15015, 17464, 19029 and 19511: a value assigned through `*&x` of a
 * nested-block local, a member-array element of a member name shared by two
 * structs, a pre-increment through `*&p`, sizeof of a register scalar, and a
 * goto that leaves a block with no variable-length array before one with it,
 * and a struct passed by value as `*p` of a nested-block pointer. */

#include <stdint.h>
#include <stdio.h>

struct S0 {
    int32_t m0;
    int32_t m1;
    uint16_t m2 : 15;
    uint8_t m3;
};
struct S1 {
    struct S0 m0;
    uint32_t m1[2];
    uint16_t m2 : 8;
};
struct S2 {
    int16_t m0 : 13;
    uint8_t m1;
    uint32_t m2[2];
    int32_t m3;
};

static struct S1 gs = { { 0, 65536, 28810, 1 }, { 0xffffffb5UL, 0xdeadbeefUL }, 92 };
static uint8_t gb[4] = { 0, 1, 2, 3 };
static uint32_t g32;
static unsigned gu = 10;
static int32_t g7 = -129;

static uint32_t assign_through_address(void)
{
    uint32_t r = 0;
    {
        uint8_t b = 1;
        r += (*&b) = (uint32_t)0xffffff07UL;
    }
    {
        uint16_t b = 1;
        r += (*&b) = (-128);
    }
    {
        uint8_t b = 0x5f;
        r += (*&b) ^= (uint32_t)0xffffff07UL;
    }
    {
        uint8_t b = 0x5f;
        r += (*&b) |= (uint32_t)0xffffff07UL;
    }
    {
        uint8_t b = 0x5f;
        r += (*&b) += 0x1ff;
    }
    return r;
}

static uint32_t return_assign_through_address(int which)
{
    if (which == 0) {
        uint8_t b = 1;
        return (*&b) = (uint32_t)0xffffff07UL;
    }
    if (which == 1) {
        uint16_t b = 1;
        return (*&b) = (-128);
    }
    {
        uint8_t b = 0x5f;
        return (*&b) ^= 0xff07;
    }
}

static uint32_t member_array_compare(void)
{
    uint32_t r = 0;
    {
        struct S1 *cl = &(struct S1){ { 0, 65536, 28810, 1 },
                                      { 0xffffffb5UL, 0xdeadbeefUL }, 92 };
        if (cl->m1[1] <= 1)
            r += 1;
    }
    {
        struct S1 *cl = &gs;
        if (cl->m1[1] > 1)
            r += 2;
    }
    {
        struct S1 cl = gs;
        if (cl.m1[1] <= 1)
            r += 4;
        r += cl.m1[1] >> 28;
    }
    {
        struct S1 *cl = &gs;
        r += cl->m1[1] / 0x10000000UL;
        r += cl->m1[1] > (uint32_t)cl->m0.m1;
    }
    return r;
}

static uint32_t member_array_through_block_pointer(void)
{
    {
        struct S2 *cl = &(struct S2){ .m0 = -3140, 254,
                                      .m2 = { 0xffffffffUL, 0xdeadbeefUL },
                                      .m3 = 1 };
        g7 = ((uint16_t)1) | (*cl).m2[1];
    }
    return (uint32_t)g7;
}

static uint32_t pre_step_through_address(void)
{
    uint32_t r = 0;
    {
        uint8_t *q = gb + 1;
        r = (*(++(*&q)));
    }
    {
        uint8_t *q = gb + 4;
        r = r * 10 + (*(--(*&q)));
    }
    {
        _Bool flags[4] = { 0, 1, 1, 1 };
        _Bool *q = flags + 4;
        g32 = (*(--(*&q)));
    }
    return r * 10 + g32;
}

static int register_sizeof(void)
{
    int r = 0;
    {
        register unsigned short b;
        gu -= sizeof(b);
        r += sizeof b;
    }
    {
        register short b;
        r += sizeof(b) * 10;
    }
    {
        register char b;
        r += sizeof(b) * 100;
    }
    return r + (int)gu * 1000;
}

static int goto_out_of_vla(int n)
{
    int r = 0;
    {
        int b;
        if (n == 1)
            goto done;
        b = n;
        r += b;
    }
    {
        int v[(n & 3) + 2][3];
        if (n != 2)
            goto done;
        v[0][0] = 5;
        r += v[0][0];
    }
done:
    return r + n * 10;
}

static unsigned by_value_arg(x0, x1, x3)
    int32_t x0;
    struct S2 x1;
    unsigned short x3;
{
    return (unsigned)(x3 | 1) + x1.m1 + (unsigned)x0;
}

static unsigned by_value_from_block(void)
{
    unsigned r;
    {
        struct S2 *p = &(struct S2){ 7305, 3, { 1, 2 }, 9 };
        r = by_value_arg(1L, (*p), 4);
    }
    return r;
}

int main(void)
{
    int i;

    printf("%lx\n", (unsigned long)assign_through_address());
    for (i = 0; i < 3; i++)
        printf("%lx ", (unsigned long)return_assign_through_address(i));
    printf("\n");
    printf("%lu\n", (unsigned long)member_array_compare());
    printf("%lx\n", (unsigned long)member_array_through_block_pointer());
    printf("%lu\n", (unsigned long)pre_step_through_address());
    printf("%d\n", register_sizeof());
    for (i = 0; i < 4; i++)
        printf("%d ", goto_out_of_vla(i));
    printf("\n");
    printf("%u\n", by_value_from_block());
    return 0;
}
