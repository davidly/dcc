#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid q;
    int16_t i = 1, j = 2;
    q[i][j] = 5;
    q[0][1] = 3;
    printf("%d %d %d\n", q[1][2], q[0][1], (int)sizeof(q));
    return 0;
}
