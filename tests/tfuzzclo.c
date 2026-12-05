/* Regressions from clang-oracle seeds 1060, 1071, 1159, 1198, 1222, 1480,
 * 1665, 1927, 2161, 2277, 2540, 2612, 2779, 2840 and 2971: objects declared in
 * nested blocks and for-init clauses, seen through a pointer store, an
 * address-of/dereference pair, an enumerator-first subscript, a literal-first
 * subscript, a member array shared by two structs, a VLA name reused by a
 * scalar, a stale frame offset left by a closed block, a pointer-plus-offset
 * dereference and a two-dimensional array element. */

#include <stdint.h>
#include <stdio.h>

enum { E_ZERO = 0, E_TWO = 2 };

struct S1 {
    int16_t m0[4];
    uint16_t m1;
    uint16_t m2 : 12;
    int32_t m3[2];
};
struct A {
    int32_t m3[2];
};

static int32_t ab0[4] = { -141, 16, 0, -141 };
static uint16_t a2[4] = { 255, 0x8ec1, 67, 0xffff };
static uint8_t a0[8] = { 253, 254, 0, 74, 41, 98, 0, 86 };
static int16_t a1[4] = { 7, 8, 9, 10 };
static uint8_t *gp1 = &a0[3];
static int16_t g16 = 7;
static int32_t g32 = 74565;
static int16_t g3 = 32767;
static uint16_t g5 = 47;
static long gsize = 5;
static const char *gt0 = "7(7\315[\xf6" "I";
static uint32_t g7 = 0x80000000UL;

/* Seed 1159: a _Bool post-decrement after a loop over a block pointer. */
static int bool_post_decrement(void)
{
    _Bool l1 = 1;
    {
        int32_t *q14 = &ab0[0];
        int32_t *e15 = ab0 + 4;
        while ((*&q14) < e15) {
            l1 = (*(q14++));
        }
    }
    return l1--;
}

/* Seed 1060: a store through a block-local _Bool pointer truncates to 0 or 1. */
static void bool_pointer_store(void)
{
    {
        _Bool *cl7 = &(_Bool){ 1 };
        (*(cl7 + ((-7) & 0))) = ((int16_t)((int32_t)256));
        a2[1] = (*cl7);
    }
}

/* Seeds 1071 and 1222: *&x of a block-local or for-init object. */
static int addr_deref_block(void)
{
    {
        uint32_t b10 = (int32_t)-41;
        if (1 > (*&b10)) {
            return 1;
        }
    }
    return 0;
}

static int addr_deref_for_init(void)
{
    int32_t n14 = 64;
    for (uint32_t i13 = 1; (*&i13) < n14; i13 += 7) {
        if (((int32_t)1) < (1 - (*&i13))) {
            return 0;
        }
    }
    return 1;
}

/* Seeds 1198 and 2277: an enumerator before a block-local pointer subscript. */
static int enumerator_first_subscript(void)
{
    int r;
    {
        int16_t *p = a1;
        E_TWO[p] = 5;
        r = E_ZERO[p] + E_TWO[p];
    }
    return r;
}

/* Seed 1665: a literal before a block-local pointer subscript widens. */
static void literal_first_subscript(void)
{
    {
        int8_t *cl7 = &(int8_t){ 1 };
        g7 = (0)[cl7];
    }
    printf("%lx\n", (unsigned long)g7);
    {
        int8_t *c2 = &(int8_t){ -3 };
        g7 = (0)[c2];
    }
    printf("%lx\n", (unsigned long)g7);
}

/* Seed 1927: a scalar reusing the name of an earlier block's VLA. */
static int32_t vla_name_reuse(void)
{
    int32_t r;
    {
        int32_t sb0[((gsize - 2) & 3) + 3];
        sb0[1] = 1;
    }
    {
        const int32_t sb0 = gsize;
        r = sb0;
    }
    return r;
}

/* Seed 2161: member arrays with the same name in two structs reached through
 * block-local pointers. */
static void shared_member_arrays(void)
{
    {
        struct S1 *cl23 = &(struct S1){ { 257, 255, 128, 0 }, .m1 = 3, .m2 = 1339, .m3 = { 255, 7 } };
        gp1[a2[cl23->m3[((uint32_t)0xffffff7f) & 1] & 3] & 3] = 1;
    }
    {
        struct A *p = &(struct A){ { 255, 70000 } };
        printf("%ld\n", (long)p->m3[1]);
    }
}

/* Seed 1480: an object in a later block must not share frame bytes with the
 * array of a closed sibling block. */
static long closed_block_array(int16_t x0)
{
    uint8_t c;
    if (1) {
        {
            short z[4];
            for (c = 0; c < 4; c++)
                z[c] = (uint16_t)1;
            {
                x0 += 1;
            }
        }
        const uint32_t l2 = g16;
        x0 += (int16_t)(l2 - 7);
    }
    return x0;
}

/* Seed 2971: an unsigned dereference of array-plus-offset in a block. */
static uint32_t deref_offset_divide(void)
{
    int32_t l4 = 1;
    uint32_t r;
    {
        uint32_t z[3];
        z[2] = (uint32_t)0xffffffc3UL;
        l4 = g32;
        r = *(z + 2) / l4;
    }
    return r;
}

/* Seeds 2540, 2612, 2779 and 2840: elements of a two-dimensional block array
 * keep their 32-bit type in comparisons and comma operands. */
static int two_d_compare(int32_t x2)
{
    int cv9;
    {
        int32_t z8[7][3];
        for (cv9 = 0; cv9 < 7; cv9++)
            z8[cv9][1] = x2;
        if (z8[2][1] > 91)
            return 0;
    }
    return 5;
}

static int two_d_comma_compare(int32_t x2)
{
    uint8_t cv9, cv10;
    {
        int32_t z8[7][3];
        for (cv9 = 0; cv9 < 7; cv9++)
            for (cv10 = 0; cv10 < 3; cv10++)
                z8[cv9][cv10] = x2 ^ cv9 ^ cv10;
        {
            uint32_t b11 = ((uint8_t *)&g3)[g5 & 1];
            if (((b11 &= (-32767 - 1)), z8[2][129 & 1]) > gt0[((uint32_t)100) & 7]) {
                return b11;
            }
        }
    }
    return 5;
}

static int two_d_divide(int32_t x2)
{
    {
        int32_t z8[7][3];
        z8[2][1] = x2;
        if (z8[2][1] / 91 > 0)
            return 0;
    }
    return 5;
}

static long const_init_vla_sizeof(void)
{
    int32_t z9[((gsize) & 3) + 4];
    z9[0] = 1;
    {
        const long o14 = (sizeof(z9) + 15) % 7;
        const long o15 = ((struct { long v; }){ (long)sizeof(z9) }).v;
        return o14 * 100 + o15 + z9[0];
    }
}

int main(void)
{
    int i;

    printf("%d\n", bool_post_decrement());
    bool_pointer_store();
    printf("%u\n", (unsigned)a2[1]);
    printf("%d %d\n", addr_deref_block(), addr_deref_for_init());
    printf("%d\n", enumerator_first_subscript());
    literal_first_subscript();
    printf("%ld\n", (long)vla_name_reuse());
    shared_member_arrays();
    for (i = 0; i < 8; i++)
        printf("%d ", a0[i]);
    printf("\n");
    printf("%ld\n", closed_block_array(-231));
    printf("%lx\n", (unsigned long)deref_offset_divide());
    printf("%d %d %d\n", two_d_compare(2147483647L), two_d_comma_compare(2147483647L),
           two_d_divide(2147483647L));
    printf("%ld\n", const_init_vla_sizeof());
    return 0;
}
