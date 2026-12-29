/* BUG-340: a subscript of a row behind a comma steps by an element of the row. */
#include <stdint.h>
#include <stdio.h>

static int16_t c[6] = { 1, 2, 3, 4, 5, 6 };
static int16_t *m[2][2] = { { c, c + 1 }, { c + 2, c + 3 } };
static int8_t b[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };
static int32_t w[2][2][3] = { { { 1, 2, 3 }, { 4, 5, 6 } }, { { 7, 8, 9 }, { 10, 11, 12 } } };

int main(void)
{
    int16_t *(*r)[2] = m;
    int8_t (*q)[4] = b + 1;
    int32_t (*s)[2][3] = w;
    int32_t (*u)[3] = w[1];
    int16_t i = 1;

    printf("%d %d\n", *(0, *r)[1], *(0, *r)[i]);
    printf("%d %d\n", (0, *q)[1], (i, (0, *q))[2]);
    printf("%ld %ld\n", (long)(0, *s)[1][2], (long)(0, *u)[1]);
    printf("%ld %ld\n", (long)(0, s[1])[1][0], (long)(0, *(u + 1))[i]);
    (0, *q)[3] = 77;
    (0, *u)[2] += 5;
    (0, *r)[1] = c + 5;
    printf("%d %ld %d\n", b[1][3], (long)w[1][0][2], *m[0][1]);
    printf("%d\n", (int)(&(0, *q)[3] - b[0]));
    return 0;
}
