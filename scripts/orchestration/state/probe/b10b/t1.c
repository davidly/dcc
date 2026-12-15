#include <stdio.h>
#include <stdint.h>
struct P { int32_t a; int32_t b; };
int main(void)
{
    struct P g[2][2] = { [1][0] = {1, 2}, [0][1] = {3, 4} };
    int i, j;
    for (i = 0; i < 2; i++) for (j = 0; j < 2; j++) printf("%d %d\n", (int)g[i][j].a, (int)g[i][j].b);
    return 0;
}
