/* BUG-299: a row-pointer parameter of an inlined function. */
#include <stdint.h>
#include <stdio.h>

static inline int32_t get(int16_t (*p)[3]) { return p[1][2] + (int32_t)sizeof *p; }

int main(void)
{
    int16_t m[2][3];
    m[1][2] = 77;
    printf("%ld\n", (long)get(m));
    return 0;
}
