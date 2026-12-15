#include <stdio.h>
int main(void)
{
    int r = 0;
    int a[3];
    a[0] = 1; a[1] = 2; a[2] = 3;
    { int *a2 = a; r += a2[1]; a2++; r += *a2; }
    printf("%d\n", r);
    return 0;
}
