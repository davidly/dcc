/* T2ax1: the value of a compound shift of a 16-bit lvalue by a long count reached through a comma
 * expression is not truncated to the lvalue's type (the shift is widened to the count's width). */
#include <stdio.h>

struct S { unsigned short m; };

unsigned long shl_value(unsigned short a, long b)
{
    struct S s;

    s.m = a;
    {
        long y = b;
        return (unsigned long)(s.m <<= (y, y));
    }
}

long shr_value(short a, unsigned long b)
{
    short v = a;
    short *p = &v;

    {
        unsigned long y = b;
        return (long)(*p >>= (y, y));
    }
}

int main(void)
{
    printf("%lx\n", (unsigned long)shl_value(0xa5a5, 4L) & 0xffffffffUL);
    printf("%ld\n", shr_value(-23131, 3UL));
    return 0;
}
