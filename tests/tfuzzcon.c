/* Regressions from clang-oracle seeds 41, 46, 52, 65, 70 and 74. */

#include <stdio.h>

struct S0 { unsigned short m0; unsigned char m1; unsigned short m2; };

static int g[4] = { 7, 8, 9, 10 };
static int sink[4];
static volatile int vzero;

/* Seed 65: a VLA in a dead else-branch must not reserve frame slots at entry. */
static int vla_dead(short x0)
{
    unsigned l1 = 1;
    int j7 = 0;
    if (1) {
        { char g8 = 1; { int b4 = 129; (void)b4; } (void)g8; }
    } else {
        signed char f2[(l1 & 3) + 2];
        f2[0] = 1;
        j7 += f2[0];
    }
    sink[1] = g[(l1++, x0) & 3];
    return j7;
}

int main(void)
{
    struct S0 s0;
    int z[(1, 5) & 3 + 8];
    long c = '\xff';
    long d = '\377';
    int i;

    /* Seeds 41: char literals are signed outside #if. */
    printf("%ld %ld %ld %ld\n", c, d, '\xff' % -93L, '\xff' / -93L);

    /* Seed 46: out-of-order designators keep 16-bit members whole. */
    vzero = 0;
    s0 = (struct S0){ .m2 = 0, .m1 = (unsigned short)1, .m0 = 9193 };
    printf("%u %u %u\n", s0.m0, s0.m1, s0.m2);
    s0 = (struct S0){ .m1 = 0x12, .m0 = 0x3456 };
    printf("%u %u %u\n", s0.m0, s0.m1, s0.m2);

    /* Seed 52: constant division by zero in an unevaluated initializer. */
    if (vzero) {
        int a[2] = { 5 / 0, 1 };
        struct S0 *p = &(struct S0){ 1 % 0, 2, 3 };
        printf("%d %u\n", a[0], p->m0);
    }

    /* Seeds 70 and 74: a comma operator makes an array bound variable. */
    for (i = 0; i < (int)(sizeof z / sizeof z[0]) && i < 1; i++)
        z[i] = 4;
    printf("%d %u\n", z[0], (unsigned)(sizeof z / sizeof z[0]));

    sink[0] = vla_dead(2);
    printf("%d %d\n", sink[0], sink[1]);
    return 0;
}
