#include <stdio.h>
/* call target of an inline callee captured by a caller local function pointer */
int helper(int x)
{
    return x * 3;
}
static int other(int x)
{
    return x + 1000;
}
static inline int viah(int x)
{
    return helper(x) + 1;
}
int run(int n)
{
    int (*helper)(int) = other;
    return viah(n) + helper(n);
}
int main(void)
{
    printf("%d\n", run(2));
    return 0;
}
