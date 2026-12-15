#include <stdio.h>

static inline int addp(int x)
{
    struct { int lo; int hi; } t;
    t.lo = x;
    t.hi = x + 1;
    return t.lo + t.hi;
}

int f(int k)
{
    struct { int u; } own;
    own.u = addp(k) + addp(k + 2);
    return own.u + addp(3);
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
