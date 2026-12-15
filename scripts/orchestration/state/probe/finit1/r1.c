#include <stdio.h>
#include <stdint.h>
struct P { int16_t x, y; };
struct P w[2][2] = { {1,2}, {3,4} };
struct P v[2][2] = { {1,2,3,4}, {5,6} };
struct P u[2][2] = { 1,2,3,4,5,6,7,8 };
struct P t[2][2] = { {{1,2}}, {{3,4},{5,6}} };
struct P q[2][2][2] = { {{1,2},{3,4}}, {5,6,7,8} };
struct P z[][2] = { {1,2}, {3,4} };
static void dump(const char *n, const struct P *p, int c)
{
    int i;
    printf("%s:", n);
    for (i = 0; i < c; ++i) printf(" %d,%d", (int)p[i].x, (int)p[i].y);
    printf("\n");
}
int main(void)
{
    static struct P sw[2][2] = { {1,2}, {3,4} };
    static struct P sv[2][2] = { {1,2,3,4}, {5,6} };
    static struct P su[2][2] = { 1,2,3,4,5,6,7,8 };
    dump("w", &w[0][0], 4);
    dump("v", &v[0][0], 4);
    dump("u", &u[0][0], 4);
    dump("t", &t[0][0], 4);
    dump("q", &q[0][0][0], 8);
    dump("z", &z[0][0], 2);
    printf("%d\n", (int)sizeof(z));
    dump("sw", &sw[0][0], 4);
    dump("sv", &sv[0][0], 4);
    dump("su", &su[0][0], 4);
    return 0;
}
