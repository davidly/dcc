#include <stdio.h>

int f(int k)
{
    struct {
        struct Named { int z; } nn;
        enum { EA = 3, EB } e;
        int w;
    } a;
    struct Named other;
    a.nn.z = k;
    a.e = EB;
    a.w = EA;
    other.z = 1;
    return a.nn.z + a.e + a.w + other.z;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
