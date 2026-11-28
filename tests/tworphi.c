/* `if (w || w)` on two static word fields folds into one combined test.
 * The fold replaces the conditional's terminal branch, so it must also emit
 * that branch's PHI copies: with an empty false arm the copy of `a2` into
 * the conditional's result is owned by this edge (typed-tree fuzz seed
 * 3001957 returned a stale result slot instead of a2). */
#include <stdio.h>

struct { char pad; unsigned f0; unsigned char f1; long f2; } m3;
unsigned o3;

unsigned pick(unsigned a0, unsigned char a1, long a2)
{
    o3 = (((m3.f0 || m3.f0)) ? ((a2 != a2)) : (a2));
    return o3;
}

int main(void)
{
    printf("%u", pick(0U, 186, 2147483647L));
    m3.f0 = 5;
    printf(" %u", pick(0U, 186, 2147483647L));
    m3.f0 = 0;
    printf(" %u %u\n", pick(0U, 186, 0x12345L), pick(0U, 186, -1L));
    return 0;
}
