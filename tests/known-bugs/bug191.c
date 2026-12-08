/* BUG-191: a local declared in a nested block or a for-init, with the name of
 * a file-scope enumeration constant, is read as the constant: `n` is 6 in
 * c_blk_if, c_blk_expr and c_for_expr instead of the local's value. The same
 * declaration at function scope is correct (c_if, c_while). */
#include <stdio.h>

enum { n = 6 };

static unsigned c_if(void)
{
    unsigned r = 0;
    int n = 1;

    if (n < 4)
        r = 1;
    return r;
}

static unsigned c_while(void)
{
    unsigned r = 0;
    int n = 1;

    while (n < 4)
        r += (unsigned)n++;
    return r;
}

static unsigned c_blk_if(void)
{
    unsigned r = 0;

    {
        int n = 1;

        if (n < 4)
            r = 1;
    }
    return r;
}

static unsigned c_blk_expr(void)
{
    unsigned r = 0;

    {
        int n = 1;

        r = (unsigned)(n < 4) + (unsigned)n;
    }
    return r;
}

static unsigned c_for_expr(void)
{
    unsigned r = 0;

    for (int n = 1; n < 2; n++)
        r = (unsigned)(n + n);
    return r;
}

int main(void)
{
    printf("%u %u %u %u %u\n", c_if(), c_while(), c_blk_if(), c_blk_expr(), c_for_expr());
    return 0;
}
