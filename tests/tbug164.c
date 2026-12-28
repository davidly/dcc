/* BUG-164: in an automatic array of structs with written dimensions a brace
 * group is a row (C99 6.7.8p20), also when it holds only scalars. */
#include <stdio.h>
#include <stdint.h>

struct P {
    int16_t x;
    int16_t y;
};
struct A {
    int8_t m[2];
    int8_t z;
};

static void show(const struct P *p, int n)
{
    int i;

    for (i = 0; i < n; i++)
        printf(" %d,%d", (int)p[i].x, (int)p[i].y);
    printf("\n");
}

int main(void)
{
    struct P w[2][2] = { { 1, 2 }, { 3, 4 } };
    struct P full[3][2] = { { 1, 2, 3, 4 }, { 5, 6 } };
    struct P mixed[2][2] = { { { 1 }, { 2 } }, { 3, 4, 5 } };
    struct P next[3][2] = { [1] = { 1, 2 }, { 3, 4 } };
    struct P cube[2][2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5 } } };
    struct A a[2][2] = { { { 1, 2 }, 3 }, { 4, 5, 6, 7 } };

    show(w[0], 4);
    show(full[0], 6);
    show(mixed[0], 4);
    show(next[0], 6);
    show(cube[0][0], 8);
    printf("%d %d %d %d %d\n", a[0][0].m[1], a[0][0].z, a[0][1].m[0], a[1][0].z, a[1][1].m[0]);
    return 0;
}
