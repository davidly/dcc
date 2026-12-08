/* BUG-160: at file scope and in a function-scope static, a later row or
 * sub-array brace does not clear an earlier designated element it covers
 * (C99 6.7.8p19: a later initializer overrides an earlier one for the same
 * subobject). `[0][1] = {1, 2}` followed by `[0] = {{3}}` leaves w[0][1] set;
 * likewise `.m[1][1] = 1` followed by `.m[1] = {3}`. The local forms are
 * correct. */
#include <stdio.h>
#include <stdint.h>

struct P {
    int16_t x;
    int16_t y;
};

struct Q {
    int16_t k;
    int16_t m[2][2];
};

struct P w[2][2] = { [0][1] = { 1, 2 }, [0] = { { 3 } } };
struct Q v = { .m[1][1] = 1, .m[1] = { 3 } };

int main(void)
{
    printf("%d %d %d %d\n", (int)w[0][0].x, (int)w[0][1].x, (int)w[0][1].y, (int)w[1][0].x);
    printf("%d %d %d\n", (int)v.m[1][0], (int)v.m[1][1], (int)v.k);
    return 0;
}
