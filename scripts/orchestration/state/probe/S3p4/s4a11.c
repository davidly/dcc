#include <stdio.h>
#include "s4h.h"
/* header callee used by two callers with a colliding local */
int one(int n)
{
    int hg = 1;
    int arr[2];
    arr[0] = hg;
    arr[1] = n;
    return hadd(n) + hptr(arr);
}
int two(int n)
{
    int x = n;
    return hadd(x) + hadd(hg);
}
int main(void)
{
    printf("%d %d\n", one(3), two(4));
    return 0;
}
