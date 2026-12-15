#include <stdio.h>

int kr(a, b)
int a;
int b;
{
    struct { int s; int d; } r;
    r.s = a + b;
    r.d = a - b;
    return r.s * r.d;
}

int main(void)
{
    printf("%d\n", kr(7, 3));
    return 0;
}
