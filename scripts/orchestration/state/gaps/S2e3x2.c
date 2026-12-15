#include <stdio.h>
int main(void)
{
    int m[2][3];
    int r = 0;
    int (*rp)[3] = m;
    m[0][1] = 2; m[1][2] = 6;
    r += (*rp)[1]; rp++; r += (*rp)[2];
    printf("%d\n", r);
    return 0;
}
