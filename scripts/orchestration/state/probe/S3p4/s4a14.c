#include <stdio.h>
/* K&R callee definitions */
int kg = 20;
static inline int kadd(a, b)
int a;
int b;
{
    return a + b + kg;
}
static inline int ksub(b, a)
int a;
int b;
{
    return a - b;
}
int main(void)
{
    int kg = 1;
    printf("%d %d\n", kadd(3, 4), ksub(10, 4) + kg);
    return 0;
}
