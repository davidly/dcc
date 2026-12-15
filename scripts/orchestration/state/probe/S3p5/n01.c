#include <stdio.h>
int g[10];
int main(void)
{
    int i, j;
    register int r, s;
    unsigned char a[16];
    for (i = 0; i < 10; i++)
        g[i] = i;
    for (j = 0; j < 8; j++)
        a[j] = j;
    for (r = 0; r < 5; r++)
        for (s = 0; s < 5; s++)
            printf("%d\n", g[r] + a[s]);
    return 0;
}
