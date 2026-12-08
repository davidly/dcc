/* BUG-164: in a function-scope non-static array of structs with a sized outer
 * dimension, each brace group is read as one struct (dcc's flattened form for
 * `struct P g[][2]`) instead of one row (C99 6.7.8p20). `{ {1, 2}, {3, 4} }`
 * fills w[0][0] and w[0][1]; C fills w[0][0] and w[1][0]. `{ {1, 2, 3, 4}, {5, 6} }`
 * is rejected. File-scope and static arrays follow C. */
#include <stdio.h>
#include <stdint.h>

struct P {
    int16_t x;
    int16_t y;
};

int main(void)
{
    struct P w[2][2] = { { 1, 2 }, { 3, 4 } };

    printf("%d %d %d %d\n", (int)w[0][0].x, (int)w[0][1].x, (int)w[1][0].x, (int)w[1][1].x);
    return 0;
}
