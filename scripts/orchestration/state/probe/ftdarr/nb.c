#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int32_t vec[4];
int main(void)
{
    int i, j;
    {
        grid pa[2];
        grid *pp = pa;
        vec v4;
        vec *pv = &v4;

        for (i = 0; i < 2; i++)
            for (j = 0; j < 3; j++)
                pa[i][1][j] = (int16_t)(i * 100 + j);
        printf("%d\n", pp[1][1][2] + pp[1][1][1]);
        for (i = 0; i < 4; i++)
            (*pv)[i] = i * 3;
        printf("%d\n", (*pv)[3] + v4[2]);
    }
    return 0;
}
