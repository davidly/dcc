#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid ui[] = {1,2,3,4,5,6,7,8,9,10,11,12};
    grid vi[] = {{{1,2,3},{4,5,6}},{{7,8,9},{10,11,12}},{{1,1,1},{2,2,2}}};
    grid wi[] = {{1,2,3,4,5,6},{7,8,9,10,11,12}};
    printf("%d %d %d %d %d %d\n", (int)sizeof ui, ui[1][1][2], (int)sizeof vi, vi[2][1][0], (int)sizeof wi, wi[1][0][1]);
    return 0;
}
