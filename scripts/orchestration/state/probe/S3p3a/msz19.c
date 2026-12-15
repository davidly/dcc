#include <stdio.h>

#define SZ() ((int)sizeof(struct { int a; char b; }))

int f(int k)
{
    int n = SZ() + SZ();
    struct { int a; char b; } v;
    v.a = k;
    v.b = (char)n;
    return n + v.a + v.b;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
