#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
static long grids(void)
{
    grid q, p;
    int16_t i, j;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            q[i][j] = (int16_t)(i * 3 + j);
    q[0][0] = 0;
    return (long)sizeof(q) * 100 + p[1][2] + q[0][1];
}
int main(void) { printf("%ld\n", grids()); return 0; }
