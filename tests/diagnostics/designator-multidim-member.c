/* A one-level subscript designator on a two-dimensional array member would
 * set the wrong element; it is diagnosed instead. */
#include <stdint.h>

struct M {
    int16_t t;
    int16_t m[2][2];
};

int f(void)
{
    struct M c[2] = { [1].m[1] = 3 };
    return c[1].m[1][0];
}
