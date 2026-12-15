#include <stdio.h>
/* callee param shadows a global of the same name */
int g = 100;
static inline int inc(int g)
{
    return g + 1;
}
static inline int both(int h)
{
    return h + g;
}
int main(void)
{
    int g2 = 5;
    printf("%d %d %d\n", inc(g * 2), inc(g2), both(g2));
    return 0;
}
