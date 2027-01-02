/* BUG-449: a local of a typedef'd array without a length takes it from the
 * initializer, as `T v[] = { ... }` does. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t V[];
typedef int16_t W[][2];
typedef char C[];
typedef int16_t *(*R)[2];
typedef R RV[];

V gv = { 4, 5, 6 };
int16_t x = 8, y = 9, *row[2] = { &x, &y };

int main(void)
{
    V v = { 1, 2, 3 }, u = { 7, 8 }, *p = &v;
    static V a = { 1, 2 }, b = { 3, 4, 5 };
    extern V gv;
    W w = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
    static W sw = { { 1, 2 }, { 3, 9 } };
    C s = "hello";
    RV r = { &row, &row };
    static RV sr = { &row, &row };
    int i;

    printf("%d %d %d %d %d\n", v[2], u[1], (*p)[1], a[1] + b[2], gv[2]);
    printf("%d %d %d\n", (int)(sizeof v / sizeof v[0]), (int)(sizeof b / sizeof b[0]), (int)sizeof s);
    printf("%d %d %d %s\n", w[2][1], sw[1][1], (int)(sizeof w / sizeof w[0]), s);
    printf("%d %d\n", *(*r[1])[1], *(*sr[1])[0]);
    for (i = 0; i < 2; ++i) {
        V q = { 9, 3, 1, 5 };

        q[i] += i;
        printf("%d %d\n", q[i], (int)(sizeof q / sizeof q[0]));
    }
    return 0;
}
