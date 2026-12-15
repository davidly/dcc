#include <stdio.h>
/* caller declares enumerators named like callee identifiers */
int v = 40;
static inline int getv(int w)
{
    int *e = &w;
    return *e + v;
}
int run(int n)
{
    int r;
    {
        enum { v = 3, e = 4, w = 5 };
        r = getv(n) + v + e + w;
    }
    return r + getv(n + 1);
}
int main(void)
{
    printf("%d\n", run(2));
    return 0;
}
