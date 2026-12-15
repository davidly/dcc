#include <stdio.h>
typedef int (*row3)[3];
int main(void)
{
    int m[2][3];
    int r = 0;
    m[0][0] = 1; m[0][1] = 2; m[0][2] = 3;
    { row3 tr = m; r += tr[0][1]; }
    printf("%d\n", r);
    return 0;
}
