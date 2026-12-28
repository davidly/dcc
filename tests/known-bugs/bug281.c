/* BUG-281: in the initializer of a later declaration, a name that a block
 * `extern` function declaration took back from an outer pointer still means the
 * pointer. A call or an assignment statement is right. */
#include <stdio.h>
#include <stdint.h>
int16_t inc(int16_t x) { return x + 1; }
int16_t dbl(int16_t x) { return x * 2; }

int main(void)
{
    int16_t (*inc)(int16_t) = dbl;

    printf("%d\n", inc(4));
    {
        extern int16_t inc(int16_t);
        int16_t (*q)(int16_t) = inc;

        printf("%d\n", q(3));
    }
    return 0;
}
