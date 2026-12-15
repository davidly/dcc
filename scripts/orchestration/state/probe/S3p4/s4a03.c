#include <stdio.h>
/* callee leading local shadows a global; caller has a local and a global of that name too */
int tab[4] = { 1, 2, 3, 4 };
int *p = tab + 2;
static inline int next(int *q)
{
    int *p = q + 1;
    return *p;
}
int run(int *base)
{
    int *p = base;
    int r;

    r = next(p);
    r += next(base + 1);
    return r;
}
int main(void)
{
    printf("%d %d\n", run(tab), *p);
    return 0;
}
