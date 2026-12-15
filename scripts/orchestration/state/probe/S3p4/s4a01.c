#include <stdio.h>
/* callee params named like the caller locals, swapped arguments */
static inline int sub(int a, int b)
{
    return a - b;
}
static inline int mix(int b, int a)
{
    return a * 10 + b;
}
int main(void)
{
    int a = 7;
    int b = 3;
    printf("%d %d %d %d\n", sub(a, b), sub(b, a), mix(a, b), mix(b, a));
    return 0;
}
