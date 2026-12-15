#include <stdio.h>
#include <stdint.h>

int32_t x = 77;

static int32_t f2(int32_t q)
{
    q = x + 1;
    int32_t y = q;
    {
        int32_t *x = &y;
        q = *x;
    }
    return q + x;
}

static int32_t f3(int32_t q)
{
    q = x + 1;
    int32_t x = q;
    return x;
}

int main(void)
{
    printf("%ld\n", (long)f2(109));
    printf("%ld\n", (long)f3(1));
    return 0;
}
