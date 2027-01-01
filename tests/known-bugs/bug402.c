/* A step by one of `*(c ? &a : &b)` whose result is not used is lost. */
#include <stdio.h>
#include <stdint.h>

static void step(int16_t z)
{
    int16_t a = 1, b = 2;

    ++*(z ? &a : &b);
    printf("%d %d\n", a, b);
}

int main(void)
{
    step(0);
    step(1);
    return 0;
}
