/* BUG-108: a designator that subscripts a multi-dimensional array member
 * (`.m[1][0] = 3`) is rejected with DCC-E1002 "multi-dimensional array
 * initializer designator unsupported". A one-level `.m[1] = ...` on such a
 * member gets the same diagnostic. The same designators on a one-dimensional
 * array member work. */
#include <stdio.h>
#include <stdint.h>

struct T {
    int16_t k;
    int16_t m[2][2];
};

int main(void)
{
    struct T t = { .m[1][0] = 3 };

    printf("%d %d\n", (int)t.m[1][0], (int)t.k);
    return 0;
}
