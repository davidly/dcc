#include <stdio.h>
int main(void)
{
    int m[2][3];
    int r = 0;
    m[0][1] = 2; m[1][2] = 6;
    { int (*p)[3] = m; r += p[1][2]; }
    printf("%d\n", r);
    return 0;
}
