/* T1 row 4: function-pointer local in a nested block (funcptr prototype snapshot) and its hoisted twin. */
#include <stdio.h>
long r1, r2;

long twice(long a)
{
    return a * 2L;
}

void nested(int n)
{
    {
        long (*fp)(long) = twice;
        r1 = fp(40000L + n) >> 1;
    }
}

void hoisted(int n)
{
    long (*fp)(long) = twice;
    r2 = fp(40000L + n) >> 1;
}

int main(void)
{
    nested(3);
    hoisted(3);
    printf("%ld %ld\n", r1, r2);
    return r1 != r2;
}
