/* A later braced initializer for an entire row, sub-array or struct resets
 * the omitted elements that an earlier designator set (BUG-160, C99
 * 6.7.8p19/21), without clearing sibling rows, sibling fields or sibling
 * objects. A designator that names only one element must not reset its whole
 * row. File scope and function-scope statics take the same initializer path;
 * the controls check the single-element and sibling-preservation rules. */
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

/* Multidimensional struct array: [0][1] = {1, 2} is then overridden by the
 * row brace [0] = {{3}}; w[0][1] must read 0 and row 1 must survive. */
struct P w[2][2] = { [0][1] = { 1, 2 }, [0] = { { 3 } } };

/* Array member of a struct: .m[1][1] = 1 is then overridden by .m[1] = {3};
 * the sibling field k must survive both initializers. */
struct Q v = { .k = 6, .m[1][1] = 1, .m[1] = { 3 } };

/* Control: a single-element designator names one struct and must not reset
 * the rest of the row. */
struct P r[2][2] = { [0][1] = { 5, 6 } };

/* Control: a later single-element designator still wins over an earlier
 * whole-row brace. */
struct P z[2][2] = { [0] = { { 3 } }, [0][1].x = 7 };

static int32_t tail(void)
{
    /* Static locals: the same file-scope initializer path. */
    static struct P sw[2][2] = { [0][1] = { 1, 2 }, [0] = { { 3 } } };
    static struct Q sv = { .k = 6, .m[1][1] = 1, .m[1] = { 3 } };
    return (int32_t)sw[0][0].x * 1000000 + (int32_t)sw[0][1].x * 100000 +
           (int32_t)sw[0][1].y * 10000 + (int32_t)sw[1][0].x * 1000 +
           (int32_t)sv.m[1][0] * 100 + (int32_t)sv.m[1][1] * 10 +
           (int32_t)sv.k;
}

int main(void)
{
    printf("%d %d %d %d\n", (int)w[0][0].x, (int)w[0][1].x,
           (int)w[0][1].y, (int)w[1][0].x);
    printf("%d %d %d %d\n", (int)v.m[1][0], (int)v.m[1][1],
           (int)v.m[0][0], (int)v.k);
    printf("%d %d %d %d\n", (int)r[0][0].x, (int)r[0][1].x,
           (int)r[0][1].y, (int)r[1][0].x);
    printf("%d %d %d\n", (int)z[0][0].x, (int)z[0][1].x, (int)z[0][1].y);
    printf("%ld\n", (long)tail());
    return 0;
}