#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int16_t v4[4];
int main(void)
{
    v4 a;
    v4 *pv = &a;
    v4 **ppv = &pv;
    v4 *va[3];
    grid *pa[2];
    printf("%d\n", (**ppv)[1]);
    return 0;
}
