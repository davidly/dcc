#include <stdint.h>
#include <stdio.h>
typedef int16_t grid[2][3];
typedef int16_t vec[4];
typedef vec vec2[2];
struct holder { int16_t tag; grid g; vec v, w; vec2 x; vec t[2]; };
static struct holder gh = { 1, {{1,2,3},{4,5,6}}, {7,8,9,10}, {11,12,13,14}, {{1,2,3,4},{5,6,7,8}}, {{9,9,9,9},{8,8,8,8}} };
int main(void)
{
    struct holder h;
    int16_t i, j;
    long s = 0;
    h.tag = 3;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            h.g[i][j] = (int16_t)(h.tag + i * 3 + j);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            s += h.g[i][j];
    for (i = 0; i < 4; i++) { h.v[i] = i; h.w[i] = 10 + i; }
    for (i = 0; i < 4; i++) s += h.v[i] * h.w[i];
    for (i = 0; i < 2; i++) for (j = 0; j < 4; j++) { h.x[i][j] = i + j; h.t[i][j] = i * j; }
    for (i = 0; i < 2; i++) for (j = 0; j < 4; j++) s += h.x[i][j] * 3 + h.t[i][j];
    for (i = 0; i < 2; i++) for (j = 0; j < 3; j++) s += gh.g[i][j];
    printf("%ld %d %d %d %d %d\n", s, (int)sizeof(struct holder), (int)sizeof(h.g), (int)sizeof(h.x[1]), gh.x[1][3], gh.t[1][0]);
    return 0;
}
