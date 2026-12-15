#include <stdio.h>
int g = 3;
int main(void)
{
    int m[2][3];
    int r = 0, k;
    for (k = 0; k < 3; k++) { m[0][k] = k + 1; m[1][k] = k + 4; }
    { int (*rp)[3] = m; r += (*rp)[1]; rp++; r += (*rp)[2]; }
    { int *p = &g; r += *p; }
    { int *p = &g; r += *p; }
    printf("%d\n", r);
    return 0;
}
