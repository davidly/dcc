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
