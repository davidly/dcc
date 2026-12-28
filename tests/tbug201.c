/* BUG-201: an enumerator declared in a block must hide a parameter of the same
 * spelling in the declaration initializer of a nested block. With `int m`
 * hidden by `enum { m = 6 }`, `int y = m;` reads the parameter (3) instead of
 * the enumerator, so the program prints 12 instead of 15. An assignment
 * `y = m;` after the declaration is read correctly. */
#include <stdio.h>

static unsigned f0(int m)
{
    unsigned long r = 9;

    {
        enum { m = 6 };

        {
            int y = m;

            r += y;
        }
    }
    return (unsigned)r;
}

int main(void)
{
    printf("%u\n", f0(3));
    return 0;
}
