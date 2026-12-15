#include <stdint.h>
#include <stdio.h>
static void chk(const char *name, long got, long exp)
{
    if (got != exp) printf("FAIL %s\n", name);
}
int main(void)
{
    int i, j;
    {
        int16_t pa[2][2][3];
        int16_t (*pp)[2][3] = pa;

        for (i = 0; i < 2; i++)
            for (j = 0; j < 3; j++)
                pa[i][1][j] = (int16_t)(i * 100 + j);
        chk("ptr stride", pp[1][1][2] + (pp + 1)[0][1][1], 102 + 101);
    }
    return 0;
}
