#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
static grid fg;
static grid *gp = &fg;
int main(void)
{
    int i, j;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            (*gp)[i][j] = (int16_t)(i * 10 + j);
    printf("%d\n", fg[1][2]);
    return 0;
}
