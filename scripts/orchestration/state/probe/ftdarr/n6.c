#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int32_t vec[4];
int main(void)
{
    int i;
    {
        grid pa[2];
        grid *pp = pa;
        vec v4;
        vec *pv = &v4;
        for (i = 0; i < 4; i++)
            (*pv)[i] = i * 3;
        printf("%d\n", (*pv)[3] + v4[2] + pp[0][0][0]);
    }
    return 0;
}
