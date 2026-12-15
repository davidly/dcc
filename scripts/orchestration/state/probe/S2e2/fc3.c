#include <stdio.h>

struct S { int m; int n; };
struct S g;

void bump(void)
{
    g.m = g.m + 5;
}

int fa(void)
{
    int r;
    {
        int m = 1;
        int a = g.m;
        bump();
        int b = g.m;
        r = a * 100 + b + m;
    }
    return r;
}

int fb(void)
{
    int r;
    {
        int k = 1;
        int a = g.m;
        bump();
        int b = g.m;
        r = a * 100 + b + k;
    }
    return r;
}

int main(void)
{
    g.m = 10;
    printf("%d\n", fa());
    g.m = 10;
    printf("%d\n", fb());
    return 0;
}
