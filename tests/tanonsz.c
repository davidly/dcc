/* The size of a member of an anonymous struct in a block names a local. The
 * body is parsed once before the locals exist, and that parse must not count. */
#include <stdio.h>

static int unused(void)
{
    long k = 0;
    { struct { char c[sizeof k]; } x; k = 1; }
    return (int)k;
}

static int used(void)
{
    long k = 5;
    int r;
    { struct { char c[sizeof k]; } x[2]; x[1].c[3] = 7; r = (int)sizeof x / 2 + x[1].c[3]; }
    return r - (int)sizeof k + (int)k;
}

static inline int inlined(void)
{
    char b = 3;
    { union { char c[sizeof b + 1]; int i; } u; u.i = 0; u.c[0] = b; b = u.c[0] + (char)sizeof u.c; }
    return b;
}

int main(void)
{
    printf("%d %d %d\n", unused(), used(), inlined());
    return 0;
}
