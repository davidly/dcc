#include <stdint.h>
#include <stdio.h>
int main(void)
{
    int16_t q[2][3];
    int16_t (*p)[2][3] = &q;
    int i, j;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            (*p)[i][j] = (int16_t)(i * 10 + j);
    printf("%d\n", q[1][2]);
    return 0;
}
