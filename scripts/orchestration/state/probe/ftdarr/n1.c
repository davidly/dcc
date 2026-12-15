#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid pa[2];
    grid *pp = pa;
    int i, j;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            pa[i][1][j] = (int16_t)(i * 100 + j);
    printf("%d\n", pp[1][1][2]);
    return 0;
}
