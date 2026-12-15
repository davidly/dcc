#include <stdio.h>

int f(int k)
{
    struct { int a; char b; } x;
    __typeof__(x) y;
    x.a = k;
    x.b = 1;
    y = x;
    return y.a + y.b;
}

int main(void)
{
    printf("%d\n", f(2));
    return 0;
}
