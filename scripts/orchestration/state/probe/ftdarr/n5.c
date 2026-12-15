#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int32_t vec[4];
int main(void)
{
    grid pa[2];
    grid *pp = pa;
    pa[1][1][1] = 101;
    printf("%d\n", (pp + 1)[0][1][1]);
    return 0;
}
