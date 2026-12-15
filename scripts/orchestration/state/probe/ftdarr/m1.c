#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int16_t vec[4];
struct holder { int tag; grid g; vec v; };
int main(void)
{
    struct holder h;
    h.g[1][2] = 7;
    h.v[3] = 4;
    printf("%d %d\n", h.g[1][2], h.v[3]);
    return 0;
}
