#include <stdio.h>
/* inline calling inline, both using the global g, caller has a local g */
int g = 50;
static inline int inner(int x)
{
    return x + g;
}
static inline int outer(int y)
{
    return inner(y * 2) + g;
}
int run(int n)
{
    int g = 1;
    int *pg = &g;
    return outer(n) + inner(*pg);
}
int main(void)
{
    printf("%d\n", run(3));
    return 0;
}
