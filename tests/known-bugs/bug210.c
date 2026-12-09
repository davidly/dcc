/* BUG-210: at function level, a use that precedes a later same-name local
 * declaration reads that later local instead of the outer (here file-scope)
 * object: `r = gd; int32_t gd = 100;` stores the new local's value (garbage or
 * 0 before its initializer) in `r`, and the same happens for a use inside a
 * `for` before the declaration. A nested block with the same shape is correct. */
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
