#include <stdio.h>
#include <stdint.h>

static inline int32_t h6(int32_t a, int32_t j)
{
    return (*&a) + (j & 0);
}

static int32_t f0(int32_t c)
{
    h6((int32_t)sizeof(c), c);
    return c;
}

int main(void)
{
    printf("%ld\n", (long)f0(2));
    return 0;
}
