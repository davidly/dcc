/* A cast of a row gives the address of its first element, wherever the row is
 * and whatever is done with the result (BUG-307). A step of a `row ***` or a
 * `row **` counts pointers, not elements of the row. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define OFFSET(a, b) ((int)((char *)(a) - (char *)(b)))
#define STEP(a, b) (OFFSET(a, b) / (int)sizeof(char *))

typedef int32_t row[3];
struct point { int16_t x, y; };
struct holder { int8_t m[2][3]; row *r; row **q; };

int8_t names[2][4] = { "abc", "de" };
int16_t cube[2][3][4];
float reals[2][2];
struct point grid[2][2];
row wide[3] = { { 1, 2, 3 }, { 4, 5, 70000L } };
row *list[2] = { wide, wide + 1 };
row **lists[2] = { list, list + 1 };
row **rows = list;
struct point (*pairs[2])[2] = { grid, grid + 1 };
row ***deep = lists;
struct holder h = { { { 1, 2, 3 }, { 4, 5, 6 } }, wide, list };
int16_t (*planes)[3][4] = cube;

static inline char *second(row **x) { return (char *)**x + 4; }
static inline int gap(row *x) { return OFFSET(x[1], *x); }

static int steps(row ***p)
{
    return STEP(*p + 1, *p) + 10 * STEP(&p[0][1], p[0]) + 100 * STEP(p + 1, p);
}

int main(void)
{
    struct holder *ph = &h;
    row ***l = lists;
    row **m;
    int16_t i = 1, j = 2;
    char *z;

    cube[1][2][3] = 77;
    reals[1][1] = 2.5f;
    grid[1][1].y = 9;
    printf("%s %d\n", (char *)names[i], (int)strlen((char *)names[0]));
    printf("%d %d %d\n", OFFSET(cube[i], cube), OFFSET(cube[i][j], cube), OFFSET(planes[i][j], cube));
    printf("%d %d %d\n", OFFSET(*planes[i], cube), OFFSET(**(planes + 1), cube), OFFSET((int16_t *)cube[1] + 4, cube));
    printf("%d %ld\n", ((int16_t *)cube[i])[11], (long)((int32_t *)*list[1])[2]);
    printf("%d %d\n", (int)(((float *)reals[i])[1] * 2), ((struct point *)grid[i])[1].y);
    printf("%d %d %d\n", OFFSET(h.m[1], h.m), ((int8_t *)ph->m[i])[2], OFFSET(ph->q[i][0], wide));
    printf("%d %d %d\n", OFFSET(**rows, wide), OFFSET(rows[0][1], wide), OFFSET(*(*rows + 1), wide));
    printf("%d %d %d\n", OFFSET(second(rows), wide), gap(wide), gap(h.r));
    z = i ? (char *)wide[2] : (char *)**rows;
    printf("%d %d\n", OFFSET(z, wide), (char *)wide[1] > (char *)*wide);
    printf("%d %d %d\n", STEP(*deep + 1, *deep), STEP(*l + 1, *l), steps(deep));
    m = *deep;
    ++m;
    printf("%d\n", (int)(**m)[1]);
    ++*l;
    printf("%d", (int)(***l)[1]);
    printf(" %d\n", (int)(*(*l)--)[0][0]);
    printf("%d %d\n", (int)deep[1][0][0][1], (int)(***deep)[2]);
    printf("%d %d %d\n", !*pairs[0], *pairs[i] && 1, *grid ? 3 : 4);    /* a row is never null */
    return 0;
}
