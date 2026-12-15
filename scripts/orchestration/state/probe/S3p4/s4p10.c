#include <stdio.h>
/* p10: callee global `a` captured by caller local `a`; callee local a2 */
int a;
static inline int addg(int x)
{
    return x + a;
}
static inline int shad(int x)
{
    int *a2 = &x;
    return *a2 + a;
}
int f(int n)
{
    int a = 10;
    int r = 0;
    {
        int x = 3;
        r += addg(x) + shad(a);
    }
    return r + n;
}
int main(void)
{
    a = 5;
    printf("%d\n", f(1));
    return 0;
}
