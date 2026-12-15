#include <stdio.h>
#include <stdint.h>
typedef int16_t (*row3)[3];
int main(void)
{
    int16_t m[2][3];
    int r = 0;
    row3 tr = m;
    m[0][0] = 1; m[0][1] = 2; m[0][2] = 3;
    r += tr[0][1];
    printf("%d\n", r);
    return 0;
}
