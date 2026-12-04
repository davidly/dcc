/* Regression for Clang-oracle integer seed 2039978. */
/* Sibling locals with different widths exercise deferred type repair.
 * A word store to the byte local would overwrite the loop counter. */
#include <stdio.h>
#include <stdint.h>

static int32_t state = 3;

static int count(void)
{
    int outer = 0;
    int total = 0;
    while (outer++ < 1) {
        for (int32_t i = 2; i < 7; ++i) {
            int8_t state;
            state = 1;
            total += state;
        }
        {
            unsigned short state = 1;
            int32_t other;
        }
    }
    return total;
}

int main(void)
{
    printf("%d\n", count());
    return 0;
}
