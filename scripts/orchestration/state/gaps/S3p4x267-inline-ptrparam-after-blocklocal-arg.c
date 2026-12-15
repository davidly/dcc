#include <stdio.h>
/* S3p4x267: NO collision at all (parent 59a533a0 and 356a66e0 produce the same wrong result): a small inline callee
 * `c0` that increments a global and a second inline call `c2(&q)` (pointer param, written through) in the same
 * nested block as a block-local `z` whose value is the argument of the first call.  The result of the first
 * statement (`r = (r + c0(z & 15)) & 0x3fff`) is wrong by 47 (r = 97 instead of 50).  fz2 (no block) is fine.
 * Expected (clang): 55 57   dcc: 102 57 */
short tot = 3;
static inline int c0(int x)
{
    return ++tot + x;
}
static inline void c2(short *p)
{
    *p = *p + tot;
}
int fz1(int n)
{
    int r = 43;
    short q = 1;
    {
        short z = 3;
        r = (r + c0((z & 15))) & 0x3fff;
        c2(&q);
    }
    return r + q;
}
int fz2(int n)
{
    int r = 43;
    short q = 1;
    short z = 3;
    r = (r + c0((z & 15))) & 0x3fff;
    c2(&q);
    return r + q;
}
int main(void)
{
    printf("%d\n", fz1(1));
    printf("%d\n", fz2(1));
    return 0;
}
