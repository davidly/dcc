/* File-scope arrays with an omitted outer dimension: the inferred object is
 * zero-padded over its whole extent when a designator, a positional list or
 * brace elision leaves the last row only partially initialized (BUG-161).
 * Already complete and sized arrays are controls. Each array is followed by a
 * sentinel object: an unpadded last row reads the sentinel, and a short image
 * lets the following object share the row's tail. A static local takes the
 * same file-scope initializer path. */
#include <stdio.h>
#include <stdint.h>

/* Partial last row by designator: a[1][1] must be 0, not sent_a[0]. */
int16_t a[][2] = { [1][0] = 3 };
int16_t sent_a[2] = { 7, 8 };

/* Partial last row from a plain positional list. */
int16_t b[][2] = { 1, 2, 3 };
int16_t sent_b[1] = { 93 };

/* Partial last row by brace elision. */
int16_t c[][2] = { { 1, 2 }, { 3 } };
int16_t sent_c[1] = { 94 };

/* Holes in earlier rows and a partial last row of three columns. */
int16_t d[][3] = { [0][2] = 5, [2][0] = 6 };
int16_t sent_d[1] = { 99 };

/* Three dimensions, partial last row. */
int16_t e[][2][2] = { [1][0][1] = 4 };
int16_t sent_e[1] = { 98 };

/* Char leaf size. */
char f[][4] = { [1][0] = 'x' };
char sent_f[1] = { 'z' };

/* Control: omitted dimension, already complete. */
int16_t g[][2] = { { 1, 2 }, { 3, 4 } };
int16_t sent_g[1] = { 97 };

/* Control: sized array with a partial designator. */
int16_t h[2][2] = { [1][0] = 5 };
int16_t sent_h[1] = { 96 };

/* Control: one-dimensional omitted dimension. */
int16_t i[] = { [1] = 22 };
int16_t sent_i[1] = { 95 };

static int32_t j_tail(void)
{
    /* Control: static local, same initializer path. The encoding checks the
     * inferred sizeof, the designated element and the padded tail. */
    static int16_t j[][2] = { [1][0] = 3 };
    static int16_t sent_j[1] = { 92 };
    return (int32_t)sizeof(j) * 1000 + (int32_t)j[1][0] * 100 +
           (int32_t)j[1][1] * 10 + (int32_t)sent_j[0];
}

int main(void)
{
    printf("%d %d %d %d %d %d %d\n", (int)sizeof(a), (int)a[0][0], (int)a[0][1],
           (int)a[1][0], (int)a[1][1], (int)sent_a[0], (int)sent_a[1]);
    printf("%d %d %d %d %d %d\n", (int)sizeof(b), (int)b[0][0], (int)b[0][1],
           (int)b[1][0], (int)b[1][1], (int)sent_b[0]);
    printf("%d %d %d %d %d %d\n", (int)sizeof(c), (int)c[0][0], (int)c[0][1],
           (int)c[1][0], (int)c[1][1], (int)sent_c[0]);
    printf("%d %d %d %d %d %d %d %d %d %d %d\n", (int)sizeof(d),
           (int)d[0][0], (int)d[0][1], (int)d[0][2], (int)d[1][0], (int)d[1][1],
           (int)d[1][2], (int)d[2][0], (int)d[2][1], (int)d[2][2], (int)sent_d[0]);
    printf("%d %d %d %d %d %d %d %d %d %d\n", (int)sizeof(e),
           (int)e[0][0][0], (int)e[0][0][1], (int)e[0][1][0], (int)e[0][1][1],
           (int)e[1][0][0], (int)e[1][0][1], (int)e[1][1][0], (int)e[1][1][1],
           (int)sent_e[0]);
    printf("%d %d %d %d %d %d %d %d %d %d\n", (int)sizeof(f),
           (int)f[0][0], (int)f[0][1], (int)f[0][2], (int)f[0][3],
           (int)f[1][0], (int)f[1][1], (int)f[1][2], (int)f[1][3],
           (int)sent_f[0]);
    printf("%d %d %d %d %d %d\n", (int)sizeof(g), (int)g[0][0], (int)g[0][1],
           (int)g[1][0], (int)g[1][1], (int)sent_g[0]);
    printf("%d %d %d %d %d %d\n", (int)sizeof(h), (int)h[0][0], (int)h[0][1],
           (int)h[1][0], (int)h[1][1], (int)sent_h[0]);
    printf("%d %d %d %d\n", (int)sizeof(i), (int)i[0], (int)i[1], (int)sent_i[0]);
    printf("%d\n", j_tail());
    return 0;
}