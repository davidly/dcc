/* Regressions from clang-oracle seeds 84, 109, 134, 222, 249, 257, 330, 333
 * and 381: `*&x` lvalues, and pointers and arrays declared in a nested block,
 * whose types are only known after the block is replayed. */

#include <stdio.h>

static unsigned long u32[4];
static long s32[4];
static unsigned short u16[4];
static int w[8];
static long wl[8];
static int sink[8];

/* Seeds 84, 109, 333, 381: `*&x` keeps the type of x. */
static void addr_of_scalar(void)
{
    unsigned short a = 0x8000u;
    unsigned char b = 0x80u;
    unsigned long c = 0xffffUL;
    unsigned long d = 0xfffffff0UL;
    long e = -7L;

    (*&a) >>= 1;
    (*&b) >>= 1;
    (*&c) += 1;
    (*&d) /= 3;
    (*&e) *= 3;
    printf("%u %u %lu %lu %ld\n", a, b, c, d, e);
}

/* Seeds 134 and 257: stepping a block pointer through `*&` moves by one
 * element, and its difference from the array start counts elements. */
static void addr_of_block_pointer(void)
{
    int i;

    {
        long *q = wl;
        for (i = 0; i < 3; ++(*&q), i++)
            *q = i + 1;
        printf("%d %ld %ld %ld\n", (int)(q - wl), wl[0], wl[1], wl[2]);
    }
    {
        unsigned short *q = u16 + 1;
        (*&q) += 2;
        printf("%d ", (int)(q - u16));
        (*&q) = (*&q) - 1;
        printf("%d ", (int)(q - u16));
        /* Sequence the update before observing q; printf argument order is
         * unspecified, and modifying/reading q in one call is unsequenced. */
        i = (int)((*&q)++ - u16);
        printf("%d %d ", i, (int)(q - u16));
        printf("%d\n", (int)(++(*&q) - u16));
    }
}

/* Seeds 249 and 330: a difference with a block-scoped operand counts
 * elements of the operand's own type. */
static void block_difference(int n)
{
    {
        long *x = wl + 2;
        unsigned short *y = u16 + 3;
        sink[0] = (int)(x - wl);
        sink[1] = (int)(wl - x);
        sink[2] = (int)(y - u16);
    }
    {
        unsigned long z[n + 4];
        short h[n + 4];
        unsigned char c[n + 4];

        sink[3] = (int)(&z[1] - &z[3]);
        sink[4] = (int)(&h[1] - &h[3]);
        sink[5] = (int)(&c[1] - &c[3]);
        sink[6] = (int)((z + 3) - &z[1]);
        sink[7] = (int)(&h[3] - h);
    }
    printf("%d %d %d %d %d %d %d %d\n", sink[0], sink[1], sink[2], sink[3],
           sink[4], sink[5], sink[6], sink[7]);
}

/* Seed 222: updating through a block pointer into an array of 32-bit
 * elements computes in the element's width. */
static void block_element_update(int k)
{
    int i;

    for (i = 0; i < 4; i++) {
        u32[i] = 0xf0f0f0f0UL + i;
        s32[i] = 0x10000L * (i + 1) + i;
    }
    {
        unsigned long *q = u32;
        long *r = s32;
        short v = -3;

        q[0] ^= (unsigned short)1;
        q[1] ^= 1;
        *(q + 2) ^= (unsigned short)1;
        q[k] += 7;
        q[3] -= v;
        r[0] ^= v;
        r[1] += 0x7fff;
        r[2] <<= 1;
        *(r + 3) -= (unsigned char)0x81;
    }
    printf("%lx %lx %lx %lx\n", u32[0], u32[1], u32[2], u32[3]);
    /* This regression checks 32-bit patterns. Native LP64 hosts have 64-bit
     * long, so explicitly select the low 32 bits and match %lx's unsigned type. */
    printf("%lx %lx %lx %lx\n", (unsigned long)s32[0] & 0xffffffffUL,
           (unsigned long)s32[1] & 0xffffffffUL,
           (unsigned long)s32[2] & 0xffffffffUL,
           (unsigned long)s32[3] & 0xffffffffUL);
}

int main(void)
{
    addr_of_scalar();
    addr_of_block_pointer();
    block_difference(1);
    block_element_update(2);
    return 0;
}
