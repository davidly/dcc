#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int16_t vec[4];
struct h1 { int tag; vec v; };
struct h2 { int tag; int16_t v[4]; };
int main(void)
{
    struct h1 a;
    struct h2 b;
    a.v[3] = 4;
    b.v[3] = 4;
    printf("%d %d\n", a.v[3], b.v[3]);
    return 0;
}
