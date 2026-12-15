/* T1 row 4: struct tag defined by a nested declaration (barrier span, stays on the guess) and its hoisted twin. */
#include <stdio.h>
long r1, r2;

void nested(int n)
{
    {
        struct P { long a; int b; } p;
        long w = 70000L;
        p.a = w + n;
        p.b = 3;
        r1 = (p.a << 2) + p.b;
    }
}

void hoisted(int n)
{
    struct P { long a; int b; } p;
    long w = 70000L;
    p.a = w + n;
    p.b = 3;
    r2 = (p.a << 2) + p.b;
}

int main(void)
{
    nested(3);
    hoisted(3);
    printf("%ld %ld\n", r1, r2);
    return r1 != r2;
}
