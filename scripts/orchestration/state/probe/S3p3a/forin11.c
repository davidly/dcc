#include <stdio.h>

int f(int k)
{
    int t = 0;
    for (struct { int i; int lim; } c = {0, 3}; c.i < c.lim; c.i++)
        t += c.i + k;
    for (struct { int j; } d = {1}; d.j < 4; d.j++)
        t += d.j;
    return t;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
