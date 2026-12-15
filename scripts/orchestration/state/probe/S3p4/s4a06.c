#include <stdio.h>
/* self-recursive static inline */
static inline int fact(int n)
{
    return n <= 1 ? 1 : n * fact(n - 1);
}
static inline int sum(int n)
{
    return n <= 0 ? 0 : n + sum(n - 1);
}
int main(void)
{
    int n = 5;
    printf("%d %d %d\n", fact(n), sum(n), fact(3) + sum(4));
    return 0;
}
