#include <stdio.h>
int fn(int a) { return a + 1; }
int g(int (*fp)(int), int k)
{
    return (*&fp)(k);
}
int main(void)
{
    printf("%d\n", g(fn, 2));
    return 0;
}
