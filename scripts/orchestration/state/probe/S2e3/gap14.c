#include <stdio.h>
static int f(int s)
{
    int r = 0;
    int a[3];
    a[0] = 1; a[1] = 2; a[2] = 3;
    { int *a2 = a; r += a2[1]; a2++; r += *a2; }
    return r + s;
}
int main(void)
{
    printf("%d\n", f(2));
    return 0;
}
