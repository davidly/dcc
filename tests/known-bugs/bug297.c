/* BUG-297: sizeof of a row in a constant expression. */
#include <stdint.h>
#include <stdio.h>

int16_t b[2][3];

int main(void)
{
    int8_t x[3][5], (*c)[5] = x;
    int8_t d[sizeof *b], e[sizeof c[0]];
    x[0][0] = d[0] = e[0] = 1;
    printf("%d %d\n", (int)sizeof d, (int)sizeof e + c[0][0] - 1);
    return 0;
}
