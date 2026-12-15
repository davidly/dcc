#include <stdio.h>

int f(int k)
{
    struct {
        int kind;
        union { int i; char c[2]; };
        struct { int p; int q; };
    } s;
    s.kind = k;
    s.i = 258;
    s.p = 3;
    s.q = 4;
    return s.kind + s.c[0] + s.c[1] + s.p + s.q;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
