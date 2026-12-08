/* A member designator after an array member that is not subscripted
 * (`.p.a`) names no struct, at file scope as it does in a function. */
#include <stdint.h>

struct P {
    int16_t a;
    int16_t b;
};

struct W {
    struct P p[2][2];
    int16_t k;
};

struct W gw = { .p.a = 1 };

int f(void)
{
    struct W lw = { .p.a = 1 };

    return gw.k + lw.k;
}
