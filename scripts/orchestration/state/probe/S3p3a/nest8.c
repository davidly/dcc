#include <stdio.h>

int f(int k)
{
    struct {
        struct { int a; int b; } in;
        union { int i; char c[2]; } un;
        int z;
    } o;
    o.in.a = k;
    o.in.b = 2;
    o.un.i = 300;
    o.z = 4;
    return o.in.a + o.in.b + o.un.c[0] + o.z;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
