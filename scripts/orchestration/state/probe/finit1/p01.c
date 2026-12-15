#include <stdio.h>
#include <stdint.h>
struct P { int16_t a; int16_t b; };
struct P g[2][2] = { [1] = {5, 6} };
struct P h[][2] = { {1,2}, [2] = {5, 6} };
int main(void)
{
    struct P l[2][2] = { [1] = {5, 6} };
    struct P m[][2] = { {1,2}, [2] = {5, 6} };
    printf("%d %d %d %d\n", g[1][0].a, g[1][1].a, g[0][1].a, g[0][0].a);
    printf("%d %d %d %d\n", l[1][0].a, l[1][1].a, l[0][1].a, l[0][0].a);
    printf("%d %d\n", (int)sizeof h, (int)sizeof m);
    return 0;
}
