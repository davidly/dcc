#include <stdio.h>
#include <stdint.h>
struct P { int32_t a; int32_t b; };
int main(void)
{
    struct P w[2][2] = { {{1, 2}, {3, 4}}, {{5, 6}, {7, 8}} };
    struct P u[2][2] = { [1] = {{5, 6}, {7, 8}} };
    printf("%d %d %d %d\n", (int)w[0][1].a, (int)w[1][0].b, (int)u[1][1].b, (int)u[0][0].a);
    return 0;
}
