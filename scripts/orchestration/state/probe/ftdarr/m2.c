#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid q;
    grid *p = &q;
    int i, j;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            (*p)[i][j] = (int16_t)(i * 10 + j);
    printf("%d\n", q[1][2]);
    return 0;
}
