#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid q;
    int16_t i, j;
    for (i = 0; i < 2; i++) q[i][0] = 1;
    printf("%d\n", q[1][0]);
    return 0;
}
