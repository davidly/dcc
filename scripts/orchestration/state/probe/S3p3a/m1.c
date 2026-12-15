#include <stdio.h>

#define DECL(n) struct { int a; char b; } n

int f(int k)
{
    DECL(x); DECL(y);
    x.a = k; x.b = 1;
    y.a = k + 1; y.b = 2;
    return x.a + y.a + x.b + y.b;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
