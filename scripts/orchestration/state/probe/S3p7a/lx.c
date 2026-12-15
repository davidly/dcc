/* Local externs: a block-scope extern names the global even beside a same-name local. */
#include <stdio.h>
#include <stdint.h>

int32_t gv = 5;
int16_t ga[3] = { 1, 2, 3 };

static long e1(int n)
{
    extern int32_t gv;
    long r = gv + n;
    {
        int16_t gv = 9;
        r += gv;
        {
            extern int32_t gv;
            r += gv + (long)sizeof(gv);
        }
    }
    return r;
}

static long e2(int n)
{
    extern int16_t ga[3];
    long r = ga[n % 3] + (long)sizeof(ga);
    {
        int32_t ga = 100;
        r += ga;
        {
            extern int16_t ga[3];
            r += ga[1];
        }
    }
    return r;
}

int main(void)
{
    printf("%ld %ld\n", e1(1), e2(4));
    return 0;
}
