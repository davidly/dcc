#include <stdio.h>
/* K&R callee, recursion, two inline callees using each other's names */
int ga = 3;
int gb = 4;
static inline int kr(x)
int x;
{
    return x + ga;
}
static inline int rec(int n)
{
    return n <= 0 ? ga : rec(n - 1) + gb;
}
static inline int pa(int ga2)
{
    return ga2 + gb;
}
static inline int pb(int gb2)
{
    return gb2 + ga;
}
int run(int n)
{
    int ga = 100;
    int gb = 200;
    return kr(n) + rec(2) + pa(ga) + pb(gb) + ga + gb;
}
int run2(int ga)
{
    int gb = ga * 2;
    return kr(ga) + pa(gb) + pb(ga);
}
int main(void)
{
    printf("%d %d\n", run(1), run2(5));
    return 0;
}
