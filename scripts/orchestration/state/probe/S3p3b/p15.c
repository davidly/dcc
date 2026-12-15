/* anonymous struct/union locals (S3p3a-dependent for -g only) plus labels */
#include <stdio.h>

static int anon(int n)
{
    struct { int a; char b; } s1;
    union { int i; unsigned char c[2]; } u1;
    int r;

    s1.a = n;
    s1.b = 2;
    u1.i = s1.a + s1.b;
    r = u1.c[0];
    if (r > 3)
        goto big;
    {
        struct { long l; } s2;
        s2.l = r;
        r += (int)s2.l;
    }
big:
    return r;
}

int main(void)
{
    printf("%d\n", anon(4));
    return 0;
}
