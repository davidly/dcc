#include <stdio.h>
int main(void)
{
    int r = 0;
    int arr[3];
    arr[0] = 1; arr[1] = 2; arr[2] = 3;
    { int *p = arr; r += p[1]; }
    { int *p = &r; r += *p; }
    printf("%d\n", r);
    return 0;
}
