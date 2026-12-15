/* Pre-existing (parent and fenum both wrong): a block-scope enumerator must
 * hide a parameter or outer variable of the same spelling inside a nested
 * block's declaration initializer.  Expected 15; dcc prints 12 (reads the
 * parameter).  `int y; y = m;` is right, only the initializer path is wrong. */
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
