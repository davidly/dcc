/* BUG-311: a type name in a bound or a designator leaves the declaration
 * around it alone. */
#include <stdint.h>
#include <stdio.h>

typedef int8_t R[5];
int8_t g[sizeof(R)];
static int8_t u[] = { 7, [sizeof(R)] = 1 };

int main(void)
{
    int8_t c[sizeof(R)], d[2][sizeof(R)], e[] = { 7, [sizeof(R)] = 1 };
    static int8_t f[] = { 7, [sizeof(R)] = 1 };
    struct S { int8_t m[sizeof(R)]; int8_t k; } s;
    R r[sizeof(R)];

    c[4] = d[1][4] = s.m[4] = s.k = r[4][4] = g[4] = 2;
    printf("%d %d %d %d %d\n", (int)sizeof g, (int)sizeof u, (int)sizeof c, (int)sizeof d, (int)sizeof e);
    printf("%d %d %d %d\n", (int)sizeof f, (int)sizeof s.m, (int)sizeof r, (int)sizeof r[0]);
    printf("%d %d\n", u[5] + e[5] + f[5], c[4] + d[1][4] + s.m[4] + s.k + r[4][4] + g[4]);
    return 0;
}
