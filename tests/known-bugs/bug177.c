/* BUG-177: pointer-to-array locals (`int16_t (*pp)[2][3]`, `int32_t (*pv)[4]`)
 * declared in a nested block index the wrong storage: `pp[1][1][2]` and
 * `(*pv)[3]` read garbage. The same declarations at function scope are
 * correct. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int i, j;

    {
        int16_t pa[2][2][3];
        int16_t (*pp)[2][3] = pa;
        int32_t v4[4];
        int32_t (*pv)[4] = &v4;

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
