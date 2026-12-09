/*
 * tinlcap3.c - regression test: static inline callees defined in a header and
 * called from two functions, one of which declares a local named like the
 * header's global, bind that name to the global in both callers (see
 * tinlcap1.c). Expected output comes from the host compiler.
 */
#include <stdio.h>
#include "tinlcap3.h"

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
