#include <stdio.h>
/* same inline function twice in one expression; arguments with side effects */
int calls;
int tick(void)
{
    return ++calls;
}
static inline int twice(int x)
{
    return x + x;
}
static inline int pick(int a, int b)
{
    return a > b ? a : b;
}
int main(void)
{
    int i = 1;
    int j = 10;
    int r = twice(i) + twice(j) * pick(i, j);
    r += twice(i++);
    r += pick(tick(), tick());
    r += twice(tick());
    printf("%d %d %d %d\n", r, i, j, calls);
    return 0;
}
