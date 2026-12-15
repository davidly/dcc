#include <stdio.h>
#include <stdint.h>

int8_t x = 77;

static int32_t f2(int32_t q)
{
    q = (int32_t)x;
    int32_t *x = &q;
    return *x;
}

int main(void)
{
    printf("%ld\n", (long)f2(109));
    printf("%ld\n", (long)f2(1));
    return 0;
}
