#include <stdio.h>

int f(int k)
{
    struct { int n; } s;
    unsigned char buf[10];
    unsigned char i;
    register int a, b;
    s.n = k;
    for (i = 0; i < 10; i++)
        buf[i] = (unsigned char)(i + s.n);
    for (a = 0, b = 0; a < 10; a++)
        b += buf[a];
    return b + s.n;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
