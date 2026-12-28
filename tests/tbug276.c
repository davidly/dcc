/* A static inline function that calls its function-pointer parameter
 * (BUG-276). */
#include <stdio.h>

static int next(int a)
{
    return a + 1;
}

static inline int apply(int (*k)(int), int n)
{
    return k(n) + 1;
}

int main(void)
{
    printf("%d\n", apply(next, 2));
    return 0;
}
