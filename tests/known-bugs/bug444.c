/* BUG-444: `*` of a compound literal with three dimensions. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    const int8_t (*p)[3] = *((const int8_t[1][2][3]){ { { 1, 2, 3 }, { 4, 5, 71 } } });

    printf("%d\n", p[1][2]);
    return 0;
}
