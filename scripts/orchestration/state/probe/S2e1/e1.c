#include <stdio.h>
enum { n = 6 };
static unsigned body(int k)
{
    unsigned r = 0;
    for (unsigned int n = 1; n < 4; ++n)
        r += n;
    k -= (int)((unsigned)(n & 15) & 31);
    return r + (unsigned)k;
}
int main(void)
{
    printf("%u\n", (unsigned)(body(3) & 65535u));
    return 0;
}
