/* BUG-207: a declaration in a nested block whose name has 32 or more
 * characters is rejected with DCC-E0201 "use of undeclared identifier" at its
 * first use, although C requires 63 significant characters in an internal
 * identifier. The same name at function level or a shorter name is accepted. */
#include <stdio.h>

static int f(int n)
{
    int r = 0;

    {
        int sssssssssssssssssssssssssssssss1 = 3;

        sssssssssssssssssssssssssssssss1 += n;
        r += sssssssssssssssssssssssssssssss1;
    }
    return r;
}

int main(void)
{
    printf("%d\n", f(1));
    return 0;
}
