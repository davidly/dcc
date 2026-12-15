#include <stdio.h>

int f(int k)
{
    typedef struct { int a; char b; } T;
    typedef union { int i; char c; } U;
    T t1, t2;
    U u;
    t1.a = k; t1.b = 1;
    t2 = t1;
    u.i = t2.a;
    return t2.a + t2.b + u.c;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
