#include <stdio.h>
enum { n = 6 };
static unsigned body(int k)
{
    unsigned r = 0;
    for (int n = 1; n < 4; ++n)
        r += (unsigned)n;
    return r + (unsigned)k;
}
static unsigned blk(int k)
{
    unsigned r = 0;
    {
        int n = 1;
        while (n < 4)
            r += (unsigned)n++;
    }
    return r + (unsigned)k;
}
static unsigned both(int k)
{
    unsigned r = 0;
    for (int n = 1; n < 4; ++n)
        r += 1;
    return r + (unsigned)k + (unsigned)n;
}
int main(void)
{
    printf("%u %u %u\n", body(3), blk(3), both(3));
    return 0;
}
