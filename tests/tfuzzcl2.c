/* Regressions from clang-oracle seeds 4166, 5175, 5261, 6445, 6970, 7015,
 * 7703, 8172, 9088, 9758, 9882 and 9976: pointers declared in nested blocks,
 * seen through a subscript with the integer first, a member name shared by
 * two structs, an operand of a comparison or bitwise operation, a _Bool
 * update, a struct assignment, and a variable-length array's size used as a
 * bare condition. */

#include <stdint.h>
#include <stdio.h>

struct S0 {
    int8_t m0;
    int16_t m4 : 7;
};
struct S1 {
    int32_t m0;
    uint16_t m1 : 15;
    uint32_t m2;
    int16_t m3 : 14;
    int8_t m4[2];
    int8_t m5[4];
};
struct S2 {
    uint16_t m0;
    struct {
        uint16_t m1 : 8;
        int16_t m2 : 5;
        uint32_t m3;
    };
};
struct S3 {
    int16_t a;
    int32_t b;
};

static int16_t a1[8] = { 255, 132, 279, -32767, -1, 63, 128, 0 };
static int32_t a3[4] = { -874373942, -125, 25, 280 };
static uint32_t a4[8] = { 0, 0x12345, 0xff00ff, 0xdeadbeefUL, 16, 256,
                          0x89564d90UL, 32766 };
static uint32_t ab0[2] = { 0x80000001UL, 0xffffff17UL };
static uint16_t g16;
static int32_t g32;
static int32_t s32 = -32766;

static int count_calls(void)
{
    return 3;
}

/* Seeds 5175, 6970 and 8172: the integer subscript of a block pointer is a
 * constant expression, so the pointer is not found by its position. */
static void constant_first_subscript(void)
{
    {
        uint16_t *p = &(uint16_t){ 5 };
        g16 = (((uint16_t)1) & 0)[p];
    }
    {
        uint16_t *p = &(uint16_t){ 6 };
        a1[(1 & 0)[p] & 7] = 9;
    }
    {
        uint32_t *f4 = &(uint32_t){ 32767 };
        a4[(((uint16_t)1) & 0)[f4] & 7] = ((uint16_t)1);
    }
}

/* Seeds 6445 and 9882: a local variable is the integer subscript, read and
 * updated in place. */
static void variable_first_subscript(void)
{
    short j = 2;
    {
        int32_t *p = (int32_t[4]){ -129, 1177658640, 63, 8 };
        g32 = j[p];
        a3[(j)[p] & 3] = 1;
        (j)[p] |= (*(a3 + j));
        g32 += j[p];
    }
}

/* Seed 4166: a member name that two structs share, as a bit-field in one and
 * an array in the other. */
static void shared_member_name(void)
{
    {
        struct S1 *cl = &(struct S1){ 2147483647, 8060, 0x10000, 5504, { 8, 41 },
                                      { -100, 2, 76, 63 } };
        a1[1] = cl[0].m4[0];
        a1[2] = cl->m4[1];
    }
}

/* Seeds 9088 and 9758: the type of an operand read through a block pointer
 * decides the signedness of the comparison it takes part in. */
static int compare_through_pointer(void)
{
    int r = 0;
    const uint8_t l5 = 1;
    {
        struct S2 *cl = &(struct S2){ 1, { 254, -12, 0 } };
        r |= ((cl->m3 | s32) <= 1) << 0;
        r |= ((cl->m3 | s32) > 1) << 1;
    }
    {
        uint8_t *p = &(uint8_t){ 1 };
        r |= (((-1) - (*(p + 0))) <= l5) << 2;
        r |= (((-1) - (*p)) <= l5) << 3;
    }
    return r;
}

/* Seed 7015: a _Bool updated from a 32-bit value read through a decremented
 * block pointer keeps the high half in the operation. */
static int bool_xor_through_pointer(void)
{
    register _Bool l2 = (uint16_t)1;
    {
        uint32_t *q = ab0 + 2;
        auto uint32_t *e = &ab0[0];
        while (q != e)
            l2 ^= (*(--q));
    }
    return l2;
}

/* Seed 9976: a struct assigned from the first element of a block pointer. */
static int struct_assign_from_subscript(void)
{
    {
        struct S3 *g = &(struct S3){ -129, 7 };
        (*g) = g[0];
        return g->a + (int)g->b;
    }
}

/* Seed 7703: the size of a variable-length array in a block is a runtime
 * value, and is tested directly. */
static int vla_size_condition(void)
{
    int r = 0;
    {
        int32_t z[(count_calls() & 3) + 4];
        if (sizeof(z)) {
            r += 1;
        }
        if (sizeof z)
            r += 10;
        while (sizeof(z)) {
            r += 100;
            break;
        }
    }
    return r;
}

int main(void)
{
    int i;

    constant_first_subscript();
    printf("%u %d %d\n", (unsigned)g16, a1[0], a1[6]);
    printf("%lx\n", (unsigned long)a4[0]);
    variable_first_subscript();
    printf("%ld %ld %ld %ld\n", (long)g32, (long)a3[0], (long)a3[2],
           (long)a3[3]);
    shared_member_name();
    printf("%d %d\n", a1[1], a1[2]);
    s32 = -32766;
    printf("%d\n", compare_through_pointer());
    printf("%d\n", bool_xor_through_pointer());
    printf("%d\n", struct_assign_from_subscript());
    printf("%d\n", vla_size_condition());
    for (i = 0; i < 8; i++)
        printf("%lu ", (unsigned long)a4[i]);
    printf("\n");
    return 0;
}
