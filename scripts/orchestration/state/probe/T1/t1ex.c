/* T1 row 4: extern block declaration in a nested block (view storage) and its hoisted twin. */
#include <stdio.h>
long r1, r2;
long gx = 40000L;

void nested(int n)
{
    {
        extern long gx;
        r1 = (gx << 3) + n;
    }
}

void hoisted(int n)
{
    extern long gx;
    r2 = (gx << 3) + n;
}

int main(void)
{
    nested(3);
    hoisted(3);
    printf("%ld %ld\n", r1, r2);
    return r1 != r2;
}
