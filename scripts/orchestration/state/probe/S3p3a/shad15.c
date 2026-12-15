#include <stdio.h>

int f(int k)
{
    struct { int a; } o;
    o.a = k;
    {
        struct { int a; int b; } o;
        o.a = k + 1;
        o.b = 2;
        {
            union { int a; char b; } o;
            o.a = k + 2;
            k += o.b;
        }
        k += o.a + o.b;
    }
    return k + o.a;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
