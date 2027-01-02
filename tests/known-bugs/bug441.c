/* BUG-441: an element of an array of function pointers by `1[t]`, and `(**t)()`. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t (*F)(int16_t);
static int16_t dbl(int16_t a) { return a * 2; }
static int16_t inc(int16_t a) { return a + 1; }
F t[2] = { dbl, inc };

int main(void)
{
    F h = 1[t];

    printf("%d %d %d\n", h(3), (1[t])(4), (**t)(5));
    return 0;
}
