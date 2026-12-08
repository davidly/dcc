/* A subscript designator past a bound of a multi-dimensional array, of an
 * array member, or of an array of structs is diagnosed at every level. */
#include <stdint.h>

struct M {
    int16_t t;
    int16_t m[2][2];
};

int16_t g[2][2] = { [1][2] = 3 };

int f(void)
{
    int16_t a[2][2] = { [2][0] = 3 };
    int16_t b[2][2] = { [1][2] = 3 };
    struct M c = { .m[1][2] = 3 };
    struct M d[2] = { [1].m[2][0] = 3 };

    return a[0][0] + b[0][0] + c.m[0][0] + d[0].m[0][0];
}
