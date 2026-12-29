/* BUG-375: a _Bool does not keep the constant it is set to, and a declaration
 * after `while (r--)` reads the -1. */
#include <stdio.h>
static int flag(void)
{
    register int r;
    _Bool b;

    b = 5;
    b--;
    r = b - 3;
    return r;
}
static int after(int n)
{
    register int r;
    int m;

    m = 9;
    m--;
    r = m;
    while (r--)
        n++;
    {
        int q = r;

        n += q;
    }
    return n;
}
int main(void)
{
    printf("%d %d\n", flag(), after(1));
    return 0;
}
