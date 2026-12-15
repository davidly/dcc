#include <stdint.h>
#include <stdio.h>
int main(void)
{
    int16_t pa[2][2][3];
    int16_t (*pp)[2][3] = pa;
    pa[1][1][1] = 101;
    printf("%d\n", (pp + 1)[0][1][1]);
    return 0;
}
