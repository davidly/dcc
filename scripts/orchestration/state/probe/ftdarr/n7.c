#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int32_t vec[4];
static void chk(const char *name, long got, long exp)
{
    if (got != exp) printf("FAIL %s\n", name);
}
int main(void)
{
    int i, j;
    {
        grid pa[2];
        grid *pp = pa;

        for (i = 0; i < 2; i++)
            for (j = 0; j < 3; j++)
                pa[i][1][j] = (int16_t)(i * 100 + j);
        chk("ptr stride", pp[1][1][2], 102 + 101);
    }
    return 0;
}
