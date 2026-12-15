#include <stdio.h>
#include <stdint.h>

static int32_t n = 3;

static int32_t f(void)
{
    int32_t r = n;
    int32_t n[2] = { 4, 5 };

    return r * 10 + n[1];
}

int main(void)
{
    printf("%ld\n", (long)f());
    return 0;
}
