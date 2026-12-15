#include <stdio.h>
#include <stdint.h>
struct P { int16_t a; int16_t b; };
struct T { int16_t k; int16_t m[2][3]; };
struct T gt = { .m[1][1] = 3, .k = 9 };
struct T gu = { .m = { [1][1] = 3, 4 } };
int16_t g3[][2][2] = { [1][1][0] = 5, 6, [0][1] = {7} };
int main(void)
{
    struct T t = { .m[1][1] = 3, .k = 9 };
    struct T u = { .m = { [1][1] = 3, 4 } };
    int16_t (*c)[2] = (int16_t[][2]){ [2][1] = 8, [0][0] = 1 };
    int16_t l3[][2][2] = { [1][1][0] = 5, 6, [0][1] = {7} };
    struct P pp[][2] = { [1][1] = {1,2}, [0][1].b = 4 };
    int i;
    printf("%d %d %d %d %d %d %d\n", t.k, t.m[0][0], t.m[1][0], t.m[1][1], t.m[1][2], u.m[1][1], u.m[1][2]);
    printf("%d %d %d %d %d %d %d\n", gt.k, gt.m[0][0], gt.m[1][0], gt.m[1][1], gt.m[1][2], gu.m[1][1], gu.m[1][2]);
    printf("%d %d %d %d\n", c[2][1], c[0][0], c[1][0], (int)sizeof((int16_t[][2]){ [2][1] = 8 }));
    printf("%d %d %d %d %d %d\n", l3[1][1][0], l3[1][1][1], l3[0][1][0], l3[0][0][0], (int)sizeof l3, (int)sizeof g3);
    printf("%d %d %d %d\n", g3[1][1][0], g3[1][1][1], g3[0][1][0], g3[0][0][0]);
    printf("%d %d %d %d %d\n", pp[1][1].a, pp[1][1].b, pp[0][1].b, pp[0][0].a, (int)sizeof pp);
    return 0;
}
