#include <stdio.h>
static int g[8][8];
static void fill(void)
{
    register int i, j;
    for (i = 0; i < 8; i++)
        for (j = 0; j < 8; j++)
            g[i][j] = i + j + 2;
}
static int sum(void)
{
    register int a, b, c;
    int t = 0;
    for (a = 0; a < 8; a++)
        for (b = 0; b < 8; b++)
            for (c = 0; c < 3; c++)
                t += g[a][b] + c;
    return t;
}
int main(void) { fill(); printf("%d\n", sum()); return 0; }
