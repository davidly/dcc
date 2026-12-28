/* A use before a later local of the same name reads the outer object
 * (BUG-210). */
#include <stdint.h>
#include <stdio.h>

int32_t gd = 7;

int32_t f(void)
{
    int32_t r = 0;

    r = gd;
    int32_t gd = 100;
    return r + gd;
}

int32_t g(void)
{
    int32_t s = 0;

    for (int32_t k = 0; k < 2; k++)
        s += gd;
    int32_t gd = 100;
    return s + gd;
}

int main(void)
{
    printf("%d %d\n", (int)f(), (int)g());
    return 0;
}
