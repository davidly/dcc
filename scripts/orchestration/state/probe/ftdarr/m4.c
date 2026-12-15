#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid q;
    grid *p = &q;
    q[1][2] = 4;
    printf("%d\n", (*p)[1][2]);
    (*p)[0][1] = 6;
    printf("%d\n", q[0][1]);
    return 0;
}
