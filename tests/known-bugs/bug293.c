/* BUG-293: the bound of a variable-length array that names an outer object of
 * the array's own name. The scope of the array starts after its declarator, so
 * the bound is the outer object. */
#include <stdio.h>

static int f(int n)
{
    int s = n;
    {
        int s[s];
        s[0] = 1;
        return (int)(sizeof s / sizeof s[0]) + s[0];
    }
}

int main(void)
{
    printf("%d\n", f(4));
    return 0;
}
