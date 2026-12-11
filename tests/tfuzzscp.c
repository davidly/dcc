/* Regressions from clang-oracle seeds 472, 486, 517, 541, 605, 611, 639, 673,
 * 691, 760, 766, 797, 800, 828, 841 and 980: subscripts written index-first
 * on pointers declared in nested blocks, bit-fields and byte narrowing seen
 * through a block declaration, block objects shadowing globals, VLA frame
 * slots, and the type of a literal subscript on an unsigned array. */

#include <stdint.h>
#include <stdio.h>

struct S0 {
    int8_t m0;
    uint8_t m1;
};
struct S1 {
    uint8_t m0;
    uint16_t m1 : 5;
    struct S0 m2;
};
union U0 {
    int8_t m0[2];
    uint32_t m2;
};
struct S3 {
    int16_t m1;
};

static uint32_t a4[4] = { 0xffffffffUL, 8, 0xffffff7fUL, 79 };
static uint16_t a2[4] = { 0x8000u, 1000, 0xff2cu, 63 };
static uint16_t u16[4] = { 0xff7fu, 1, 2, 3 };
static union U0 u1[2] = { { { 3, 4 } }, { { 5, 6 } } };
static uint8_t m2d[4][4] = { { 31, 92, 31, 254 }, { 44, 254, 213, 232 } };
static struct S3 s3 = { -1 };
static unsigned gk = 3;
static int g[8];
static short g3 = 11902;
static unsigned long gl[4];
static int8_t r[4];

/* Seeds 472, 486, 605, 639, 673, 797, 800: an int literal subscript before
 * the pointer of a nested block, in every kind of statement. */
static int reversed_index(unsigned sel)
{
    int total = 0;
    int i;

    for (i = 1; i < 2; i++) {
        uint32_t *cl = &(uint32_t){ 1 };
        (((uint16_t)1) & 0)[cl] = 5;
        total += (int)cl[0];
    }
    switch (sel) {
    case 128:
        break;
    default: {
        uint8_t *cl = &(uint8_t){ 1 };
        ++(1 & 0)[cl];
        total += cl[0];
    } break;
    }
    {
        uint32_t *cl = &(uint32_t){ 9 };
        (0)[cl]--;
        total += (int)cl[0];
    }
    if (sel) {
        int8_t *cl = &(int8_t){ 1 };
        (0)[cl] = 0x6e;
        total += cl[0];
    }
    {
        int8_t *h = &(int8_t){ 1 };
        (0)[h] = 7;
        (0)[h] += 3;
        total += h[0];
    }
    {
        int16_t *q = (int16_t[3]){ 10, 20, 30 };
        (2)[q] -= 5;
        (1)[q]++;
        (0)[q] = 3;
        total += q[1] + q[2] + (2)[q] + (0)[q];
    }
    return total;
}

/* Seed 517: a bit-field read through a block pointer, where the member name
 * is also a plain member of another structure. */
static void bit_field_read(void)
{
    {
        struct S1 *w = &(struct S1){ 1, 28, { 127, 200 } };
        struct S3 *w3 = &s3;
        u1[1].m2 = w->m1;
        r[0] = (int8_t)w->m1;
        r[1] = (int8_t)w3->m1;
    }
    printf("%lu %d %d\n", (unsigned long)u1[1].m2, r[0], r[1]);
}

/* Seeds 611 and 760: a block local initialised from an array or a constant
 * is not a byte just because the array it feeds is also read elsewhere. */
static short narrow_from_array(unsigned short x)
{
    {
        register int16_t b;
        b = a2[2];
        if (x >= (uint16_t)b)
            return 0;
        g3 = 1;
    }
    return g3;
}

static void narrow_to_array(void)
{
    {
        register short b;
        b = 8356;
        a4[1] = b;
    }
    printf("%lx %u\n", (unsigned long)a4[1], (unsigned)g3);
}

/* Seed 841: `*(*&q)` names the block pointer's target. */
static void addr_of_addr(void)
{
    {
        uint32_t *q5 = &a4[0];
        (*(*&q5)) ^= 1UL;
        printf("%lx\n", (unsigned long)a4[0]);
        (*(*&q5)) += 2UL;
        (*(*&q5)) |= 0x12340000UL;
    }
    printf("%lx\n", (unsigned long)a4[0]);
}

/* Seed 980: a pointer in a block hides a global union array. */
static void shadow_union_array(void)
{
    {
        uint16_t *u1 = (uint16_t[4]){ 27700, 0x8000, 0, 5 };
        u1[gk & 3] += 1;
        g[0] = *(u1 + 3);
        g[1] = u1[3];
    }
    printf("%d %d %u\n", g[0], g[1], (unsigned)u1[1].m0[0]);
}

/* Seed 766: a block array hides a global multi-dimensional array. */
static void shadow_2d_array(void)
{
    {
        uint32_t m2d[(gk & 3) + 3];
        m2d[0] = 0xffffffffUL;
        m2d[1] = 7;
        r[0] = (4 & m2d[0]);
        r[1] = m2d[1];
        m2d[2] = 5;
        r[2] = m2d[2] + 1;
    }
    {
        uint32_t m2d[5];
        m2d[0] = 0xffffffffUL;
        m2d[1] = 9;
        r[3] = (4 & m2d[0]) + m2d[1];
    }
    printf("%d %d %d %d %u\n", r[0], r[1], r[2], r[3], (unsigned)m2d[1][1]);
}

/* Seed 691: `0[array]` is an int of the element type, not a signed shift. */
static void literal_subscript_shift(void)
{
    unsigned short big = 65535u;
    unsigned flags = 0;

    if (((0)[u16] >> 10) >= big)
        flags |= 1;
    if ((u16[0] >> 10) >= big)
        flags |= 2;
    if (((0)[u16] >> 10) < big)
        flags |= 4;
    if (((1)[u16] + 0) >= big)
        flags |= 8;
    printf("%u %u\n", flags, (unsigned)((0)[u16] >> 10));
}

/* Seeds 541 and 828: a block that follows a block with a VLA reuses the
 * frame bytes of its hidden pointer and size slots, which are not free for a
 * live spilled value. */
struct S4 {
    uint16_t m0;
    struct {
        uint8_t m1;
        int16_t m2;
    };
};

static struct S4 s4 = { 1000, { 254, 100 } };
static int16_t g2 = 1000;
static int32_t g5 = 257;
static int8_t a6[8] = { 23, 8, -1, 5, 0, 116, -55, 0 };

static uint32_t vla_slot_reuse(int8_t x0[4])
{
    uint16_t l1 = s4.m0;
    register uint32_t l2 = (uint32_t)1;
    uint8_t l3 = l1;
    uint8_t cv7 = 0;
    int16_t w8 = 0;
    {
        if ((uint16_t)1) {
            {
                signed char z10[(((*((uint8_t *)&g2 + (0))) - 255) & 3) + 2];
                z10[1] = 1;
            }
            l2--;
        }
        {
            register int16_t h1 = 1;
            const uint16_t b14 = --l1;
            g5 = l3;
        }
    }
    if ((uint16_t)1) {
        l2 << (x0[3] & 31);
    }
    return 1;
}

/* A parameter or global written into a block-local array is not bounded by
 * anything in the function, so the array must keep its full width. */
static int g_wide = 300;

static int narrow_from_param(int n)
{
    int len[1];
    int sum = 0;
    int i;

    len[0] = n;
    for (i = 0; i < 3; i++)
        sum += len[0];
    return sum;
}

static int narrow_from_global(void)
{
    int len[1];

    len[0] = g_wide;
    return len[0] + 1;
}

int main(void)
{
    uint32_t vla_result;

    printf("%d\n", reversed_index(1));
    printf("%d\n", reversed_index(128));
    bit_field_read();
    printf("%d %d\n", narrow_from_array(100), narrow_from_array(65400u));
    narrow_to_array();
    addr_of_addr();
    shadow_union_array();
    shadow_2d_array();
    literal_subscript_shift();
    printf("%d %d %d\n", narrow_from_param(300), narrow_from_param(7),
           narrow_from_global());
    vla_result = vla_slot_reuse(&a6[4]);
    printf("%lu %ld\n", (unsigned long)vla_result, (long)g5);
    return 0;
}
