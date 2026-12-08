/* BUG-200: a variable length array whose bound names a parameter or local
 * that hides a file-scope enumeration constant (`enum { n = 3 };` then
 * `int a[n]` in a function with a parameter `n`) is rejected with DCC-E0401
 * "constant expression expected". The compiler before the enumeration-hiding
 * fix silently sized the array from the enumerator and miscompiled it at run
 * time. */
#include <stdio.h>

enum { n = 3 };

static int t(int n)
{
    int a[n];
    int i;
    int s = 0;

    for (i = 0; i < n; i++)
        a[i] = i + 1;
    for (i = 0; i < n; i++)
        s += a[i];
    return s;
}

int main(void)
{
    printf("%d\n", t(7));
    return 0;
}
