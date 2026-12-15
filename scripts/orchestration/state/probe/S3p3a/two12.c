#include <stdio.h>

int f(int k)
{
    struct { int a; } x;
    struct { int a; } y;
    x.a = k;
    y.a = k + 1;
    return x.a + y.a + (int)((char *)&x != (char *)&y);
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
