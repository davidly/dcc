#include <stdio.h>

#define BODY(n) int n(int k) { struct { int a; int b; } s; s.a = k; s.b = 2; return s.a + s.b; }

BODY(f1)
BODY(f2)

int g(int k)
{
    static struct { int c; } counter;
    counter.c += k;
    return counter.c;
}

int main(void)
{
    printf("%d %d %d %d\n", f1(1), f2(2), g(3), g(4));
    return 0;
}
