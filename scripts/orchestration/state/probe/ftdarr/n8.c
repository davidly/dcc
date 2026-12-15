#include <stdint.h>
#include <stdio.h>
static void chk(const char *name, long got, long exp)
{
    if (got != exp) printf("FAIL %s\n", name);
}
int main(void)
{
    int16_t pa[2][2][3];
    int16_t (*pp)[2][3] = pa;
    pa[1][1][2] = 102;
    pa[1][1][1] = 101;
    chk("ptr stride", pp[1][1][2] + (pp + 1)[0][1][1], 102 + 101);
    return 0;
}
