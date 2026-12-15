#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid q;
    int16_t i, j;
    long s = 0;

    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            q[i][j] = (int16_t)(i * 3 + j);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += q[i][j];
    printf("%ld\n", s);
    return 0;
}
