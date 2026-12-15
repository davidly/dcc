/* T1 row 4: folded const scalar in a nested block (is_const_value view, size 0) and its hoisted twin. */
#include <stdio.h>
unsigned long r1, r2;

void nested(unsigned long h)
{
    {
        const long k = 100000L;
        h = h * 31 + (unsigned long)k;
        r1 = h;
    }
}

void hoisted(unsigned long h)
{
    const long k = 100000L;
    h = h * 31 + (unsigned long)k;
    r2 = h;
}

int main(void)
{
    nested(7UL);
    hoisted(7UL);
    printf("%lu %lu\n", r1, r2);
    return r1 != r2;
}
