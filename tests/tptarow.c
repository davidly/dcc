/* Pointer-to-array declarators: the row geometry of `T (*q)[N]`, of the rows
 * of a multi-dimensional array and of a function returning a pointer to an
 * array follows each expression (sizeof, difference, subscript). */
#include <stdio.h>
#include <stdint.h>

static int32_t g2[3][3] = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
static int32_t gs[3] = {10, 20, 30};
static int16_t g3[2][2][2] = {{{1, 2}, {3, 4}}, {{5, 6}, {7, 8}}};

static int32_t (*garr(void))[3]
{
    return &gs;
}

static int32_t (*grow(int i))[3]
{
    return &g2[i];
}

static int16_t (*gplane(int i))[2][2]
{
    return &g3[i];
}

static int32_t sumrow(int32_t (*r)[3])
{
    return (*r)[0] + (*r)[1] + (*r)[2];
}

static int32_t at(int32_t (*r)[3], int i, int j)
{
    return r[i][j];
}

int main(void)
{
    int32_t m[2][3] = {{1, 2, 3}, {4, 5, 6}};
    int32_t (*q)[3] = m;
    int16_t c[2][2][2] = {{{1, 2}, {3, 4}}, {{5, 6}, {7, 8}}};
    int16_t (*row)[2] = c[1];
    int16_t (*r3)[2][2] = c;
    int i;

    printf("sizeof *q %ld %ld %ld\n", (long)sizeof *q, (long)sizeof(*q),
           (long)sizeof q[0]);
    printf("sizeof elem %ld\n", (long)sizeof(q[1][2]));
    printf("sizeof *row %ld *r3 %ld r3[0][1] %ld\n", (long)sizeof *row,
           (long)sizeof *r3, (long)sizeof r3[0][1]);
    printf("sizeof *garr() %ld *grow() %ld *gplane() %ld\n",
           (long)sizeof *garr(), (long)sizeof *grow(1), (long)sizeof *gplane(1));

    printf("q[1][2] %ld (*q)[1] %ld (*(q + 1))[2] %ld\n", (long)q[1][2],
           (long)(*q)[1], (long)(*(q + 1))[2]);
    printf("row[1][1] %d r3[1][0][1] %d\n", row[1][1], r3[1][0][1]);

    printf("diff q %ld r3 %ld\n", (long)((q + 1) - q), (long)(r3 + 1 - r3));
    printf("row-c[0] %ld row-c[1] %ld c[1]-row %ld c[1]-c[0] %ld\n",
           (long)(row - c[0]), (long)(row - c[1]), (long)(c[1] - row),
           (long)(c[1] - c[0]));

    printf("garr %ld %ld %ld\n", (long)(*garr())[2], (long)garr()[0][1],
           (long)(*garr())[0]);
    printf("grow %ld %ld %ld\n", (long)(*grow(2))[1], (long)grow(1)[1][1],
           (long)grow(0)[2][1]);
    printf("grow diff %ld %ld\n", (long)(grow(2) - grow(0)),
           (long)(grow(0) - grow(2)));
    printf("gplane %d %d\n", (*gplane(1))[1][0], gplane(0)[0][1][1]);
    printf("gplane diff %ld\n", (long)(gplane(1) - gplane(0)));

    printf("sumrow %ld %ld\n", (long)sumrow(q + 1), (long)sumrow(grow(1)));
    printf("at %ld %ld\n", (long)at(m, 1, 2), (long)at(g2, 2, 0));

    (*grow(1))[0] = 99;
    grow(2)[0][2] = 77;
    (*(q + 1))[1] = 55;
    q[0][2] += 5;
    printf("stores %ld %ld %ld %ld\n", (long)g2[1][0], (long)g2[2][2],
           (long)m[1][1], (long)m[0][2]);

    for (i = 0; i < 3; ++i)
        printf("loop %d: %ld %ld\n", i, (long)grow(i)[0][i], (long)(*grow(i))[i]);
    return 0;
}
