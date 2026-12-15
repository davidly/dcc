#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
int main(void)
{
    grid q;
    grid *p = &q;
    printf("%d\n", (int)sizeof(p));
    return 0;
}
